// printer_worker.cpp - one simulated printer (Module 3).
//
// Main thread      : waits for signals (through a pipe)
// Print thread     : reads jobs from the spooler's pipe (stdin), prints pages
// Heartbeat thread : reports the printer state once per second
#include "printer_worker.h"
#include "jam_recovery.h"
#include "page_formatter.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

using namespace std;

const size_t HEARTBEAT_GUARD = 16 * 1024;   // 16 KB guard area for the heartbeat

// The signal handler (and the print thread) write one letter into this pipe.
static int signalPipe[2];

// ---------------------------------------------------------------- M3 signals

// Wakes up the main thread with one letter.
static void wakeMainThread(char letter)
{
    ssize_t ignored = write(signalPipe[1], &letter, 1);
    (void)ignored;
}

// Signal handler: only turns the signal into a letter for the main thread.
static void onSignal(int signalNumber)
{
    int savedErrno = errno;
    if (signalNumber == SIGUSR2)
        wakeMainThread('J');                // paper jam on / off
    else if (signalNumber == SIGUSR1)
        wakeMainThread('R');                // refill the paper tray
    else
        wakeMainThread('S');                // SIGTERM, SIGINT: finish page, exit
    errno = savedErrno;
}

// Installs the handler for all signals the printer reacts to.
static void installSignals()
{
    struct sigaction action;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART;
    action.sa_handler = onSignal;
    sigaction(SIGUSR1, &action, NULL);
    sigaction(SIGUSR2, &action, NULL);
    sigaction(SIGTERM, &action, NULL);
    sigaction(SIGINT, &action, NULL);
    action.sa_handler = SIG_IGN;            // a dead spooler gives write errors
    sigaction(SIGPIPE, &action, NULL);
}

// ------------------------------------------------------------ start and stop

// Stores the settings and prepares the locks; the paper tray starts full.
PrinterWorker::PrinterWorker(int id, int jamMode, int pageMs)
{
    this->id = id;
    this->jamMode = jamMode;
    this->pageMs = pageMs;
    statusFd = -1;
    state = {};
    pthread_mutex_init(&stateLock, NULL);
    sem_init(&paper, 0, TRAY_SIZE);
}

// Opens the status FIFO and starts both threads.
bool PrinterWorker::start()
{
    if (pipe2(signalPipe, O_CLOEXEC) < 0)
        return false;
    installSignals();

    // Non-blocking open fails at once if there is no spooler. Afterwards we
    // switch back to normal writes, so that no message is ever dropped.
    statusFd = open(STATUS_FIFO, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (statusFd < 0) {
        perror("printer_worker: no spooler");
        return false;
    }
    fcntl(statusFd, F_SETFL, 0);
    stats.attach();                         // without it, statistics are off

    // M4: the heartbeat thread gets a custom guard size.
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setguardsize(&attributes, HEARTBEAT_GUARD);
    pthread_create(&printThread, NULL, printStart, this);
    pthread_create(&heartbeatThread, &attributes, heartbeatStart, this);
    pthread_attr_destroy(&attributes);
    return true;
}

// Main thread: waits for letters from the signal handler.
void PrinterWorker::run()
{
    char letter;
    while (readFull(signalPipe[0], &letter, 1)) {
        if (letter == 'S')
            break;
        if (letter == 'J')
            toggleJam();
        if (letter == 'R')
            refillTray();
    }
}

// Lets both threads finish (the print thread completes its page) and cleans up.
void PrinterWorker::shutdown()
{
    pthread_mutex_lock(&stateLock);
    state.stopping = true;
    pthread_mutex_unlock(&stateLock);
    sem_post(&paper);                       // wake it if it waits for paper
    pthread_join(printThread, NULL);
    pthread_join(heartbeatThread, NULL);
    stats.detach();
    close(statusFd);
    sem_destroy(&paper);
    pthread_mutex_destroy(&stateLock);
}

// ------------------------------------------------------ actions of the signals

// SIGUSR2: switches the paper jam on or off.
void PrinterWorker::toggleJam()
{
    pthread_mutex_lock(&stateLock);
    state.jammed = !state.jammed;
    if (state.jammed) {
        state.jamHappened = true;
        stats.addJam(id);
        sendStatus(STATUS_JAM);
    } else {
        sendStatus(STATUS_JAM_CLEARED);
    }
    pthread_mutex_unlock(&stateLock);
}

// SIGUSR1: fills the tray up to TRAY_SIZE sheets.
void PrinterWorker::refillTray()
{
    pthread_mutex_lock(&stateLock);
    int sheets = 0;
    sem_getvalue(&paper, &sheets);
    while (sheets < TRAY_SIZE) {
        sem_post(&paper);                   // one post = one sheet of paper
        sheets++;
    }
    state.noPaper = false;
    stats.addRefill(id);
    sendStatus(STATUS_REFILLED);
    pthread_mutex_unlock(&stateLock);
}

// ------------------------------------------------------------ M4 print thread

// Thread start function: calls the member function of the object.
void *PrinterWorker::printStart(void *self)
{
    ((PrinterWorker *)self)->printLoop();
    return NULL;
}

// Waits for jobs on stdin, which is the pipe from the spooler.
void PrinterWorker::printLoop()
{
    while (!isStopping()) {
        struct pollfd input = { STDIN_FILENO, POLLIN, 0 };
        if (poll(&input, 1, 100) <= 0)      // check "stopping" 10 times a second
            continue;
        JobMsg job;
        if (!readFull(STDIN_FILENO, &job, sizeof(job))) {
            wakeMainThread('S');            // end-of-file: the spooler is gone
            break;
        }
        printJob(job);
    }
}

// Prints one job page by page.
void PrinterWorker::printJob(const JobMsg &job)
{
    vector<string> pages = formatPages(job.path);
    int total = (int)pages.size() * job.copies;

    // The "paper" of the simulated printer is a text file.
    string outputName = string(PRINTED_DIR) + "/job_" + to_string(job.jobId) + ".txt";
    int output = open(outputName.c_str(),
                      O_CREAT | O_TRUNC | O_WRONLY | O_CLOEXEC, 0644);

    pthread_mutex_lock(&stateLock);
    state.jobId = job.jobId;
    state.page = 0;
    state.totalPages = total;
    state.jamHappened = state.jammed;
    sendStatus(STATUS_STARTED);
    pthread_mutex_unlock(&stateLock);

    int page = 1;
    while (page <= total) {
        if (!waitUntilJamCleared() || !takeSheet())
            break;                          // stopping

        if (feedPage()) {
            string header = "===== job " + to_string(job.jobId) + ", page " +
                            to_string(page) + " of " + to_string(total) + " =====\n";
            string text = header + pages[(page - 1) % pages.size()];
            if (text[text.size() - 1] != '\n')
                text += '\n';
            writeFull(output, text.c_str(), text.size());

            pthread_mutex_lock(&stateLock);
            state.page = page;
            stats.addPage(id);
            sendStatus(STATUS_PAGE_DONE);
            pthread_mutex_unlock(&stateLock);
            page++;
        } else {
            // M6: the jam destroyed this page, decide where to continue.
            if (!waitUntilJamCleared())
                break;
            pthread_mutex_lock(&stateLock);
            page = nextPageAfterJam(jamMode, state.page);
            state.page = page - 1;
            pthread_mutex_unlock(&stateLock);
            if (page == 1) {                // throw away the printed pages
                if (ftruncate(output, 0) == 0)
                    lseek(output, 0, SEEK_SET);
            }
        }
        if (isStopping())
            break;
    }
    close(output);

    pthread_mutex_lock(&stateLock);
    if (page > total)
        sendStatus(STATUS_FINISHED);
    state.jobId = 0;
    state.page = 0;
    state.totalPages = 0;
    pthread_mutex_unlock(&stateLock);
}

// Takes one sheet out of the tray. If the tray is empty, reports "no paper" and
// waits until SIGUSR1 refills it. Returns false if the printer is stopping.
bool PrinterWorker::takeSheet()
{
    if (sem_trywait(&paper) == 0)
        return true;

    pthread_mutex_lock(&stateLock);
    int sheets = 0;
    sem_getvalue(&paper, &sheets);
    if (sheets == 0 && !state.stopping) {   // not refilled in the meantime
        state.noPaper = true;
        sendStatus(STATUS_NO_PAPER);
    }
    pthread_mutex_unlock(&stateLock);

    while (sem_wait(&paper) < 0 && errno == EINTR) {
        // interrupted by a signal, wait again
    }
    return !isStopping();
}

// Moves one page through the printer. This takes pageMs milliseconds, split
// into small steps to notice a jam quickly. Returns false if a jam happened.
bool PrinterWorker::feedPage()
{
    int left = pageMs;
    while (left > 0) {
        int step = min(left, 10);
        usleep(step * 1000);
        left -= step;

        pthread_mutex_lock(&stateLock);
        bool jam = state.jamHappened;
        pthread_mutex_unlock(&stateLock);
        if (jam)
            return false;
    }
    return true;
}

// Waits while the paper is jammed. Returns false if the printer is stopping.
bool PrinterWorker::waitUntilJamCleared()
{
    while (!isStopping()) {
        pthread_mutex_lock(&stateLock);
        bool jammed = state.jammed;
        if (!jammed)
            state.jamHappened = false;
        pthread_mutex_unlock(&stateLock);
        if (!jammed)
            return true;
        usleep(10 * 1000);
    }
    return false;
}

// -------------------------------------------------------- M4 heartbeat thread

// Thread start function: calls the member function of the object.
void *PrinterWorker::heartbeatStart(void *self)
{
    ((PrinterWorker *)self)->heartbeatLoop();
    return NULL;
}

// Reports the state once per second, so that the spooler is always up to date.
void PrinterWorker::heartbeatLoop()
{
    int step = 0;
    while (!isStopping()) {
        if (step % 10 == 0) {
            pthread_mutex_lock(&stateLock);
            sendStatus(STATUS_HEARTBEAT);
            pthread_mutex_unlock(&stateLock);
        }
        step++;
        usleep(100 * 1000);
    }
}

// -------------------------------------------------------------------- helpers

// Returns true if the printer was told to stop.
bool PrinterWorker::isStopping()
{
    pthread_mutex_lock(&stateLock);
    bool answer = state.stopping;
    pthread_mutex_unlock(&stateLock);
    return answer;
}

// Works out the state shown in the GUI from the state struct.
int PrinterWorker::currentState()
{
    if (state.jammed)
        return PRINTER_JAMMED;
    if (state.noPaper)
        return PRINTER_NO_PAPER;
    if (state.jobId != 0)
        return PRINTER_PRINTING;
    return PRINTER_IDLE;
}

// Sends one message to the spooler. The caller holds the mutex, so messages
// leave in the same order in which the state changed.
void PrinterWorker::sendStatus(int type)
{
    StatusMsg status = {};
    status.type = type;
    status.printerId = id;
    status.workerPid = getpid();
    status.jobId = state.jobId;
    status.state = type == STATUS_FINISHED && !state.jammed ? PRINTER_IDLE
                                                            : currentState();
    status.page = state.page;
    status.totalPages = state.totalPages;
    sem_getvalue(&paper, &status.paper);
    if (!writeFull(statusFd, &status, sizeof(status)))
        wakeMainThread('S');                // nobody reads: the spooler is gone
}
