// spooler.cpp - the spooler daemon (Module 2).
//
// Main thread      : waits for signals (through a pipe) and reaps dead workers
// Receiver thread  : reads job requests from the FIFO /tmp/spool_req
// Scheduler thread : waits for a free printer and a job, then sends the job
// Status thread    : reads page/jam/finished messages from /tmp/printer_status
#include "spooler.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>

using namespace std;

const size_t SCHEDULER_STACK = 256 * 1024;  // 256 KB stack for the scheduler
const int    MAX_FINISHED    = 100;         // finished jobs kept for the list

// The signal handler writes one letter into this pipe; run() reads it.
static int signalPipe[2];

// ---------------------------------------------------------------- M3 signals

// Signal handler: only turns the signal into a letter, because very few
// functions are safe inside a handler and write() is one of them.
static void onSignal(int signalNumber)
{
    int savedErrno = errno;
    char letter = 'S';                      // SIGTERM and SIGINT: save + stop
    if (signalNumber == SIGUSR1)
        letter = 'P';                       // pause / resume
    if (signalNumber == SIGCHLD)
        letter = 'C';                       // a worker died
    ssize_t ignored = write(signalPipe[1], &letter, 1);
    (void)ignored;
    errno = savedErrno;
}

// Installs the handler for all signals the spooler reacts to.
static void installSignals()
{
    struct sigaction action;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    action.sa_handler = onSignal;
    sigaction(SIGUSR1, &action, NULL);
    sigaction(SIGTERM, &action, NULL);
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGCHLD, &action, NULL);

    // Writing to a dead worker or client must return an error, not kill us.
    action.sa_handler = SIG_IGN;
    sigaction(SIGPIPE, &action, NULL);
}

// Prints one line; a single write keeps lines from different threads whole.
static void logLine(const string &text)
{
    string line = "[spooler] " + text + "\n";
    writeFull(STDOUT_FILENO, line.c_str(), line.size());
}

// ------------------------------------------------------------ start and stop

// Stores the settings and prepares the locks.
Spooler::Spooler(int algorithm, int printerCount, string jamMode, int pageMs)
{
    this->algorithm = algorithm;
    this->printerCount = printerCount;
    this->jamMode = jamMode;
    this->pageMs = pageMs;
    nextJobId = 1;
    paused = false;
    stopping = false;
    requestFd = -1;
    statusFd = -1;
    pthread_mutex_init(&queueLock, NULL);
    pthread_cond_init(&queueChanged, NULL);
    sem_init(&freePrinters, 0, 0);
}

// Creates FIFOs, shared memory, workers and threads. Returns false on error.
bool Spooler::start()
{
    if (spoolerRunning()) {
        cerr << "A spooler is already running." << endl;
        return false;
    }
    string worker = programFolder() + "/printer_worker";
    if (access(worker.c_str(), X_OK) < 0) {
        cerr << "Cannot find " << worker << endl;
        return false;
    }
    if (pipe2(signalPipe, O_CLOEXEC) < 0) {
        perror("pipe");
        return false;
    }
    installSignals();

    if (!createFolders() || !createFifo(REQUEST_FIFO) || !createFifo(STATUS_FIFO)) {
        perror("Cannot create folders or FIFOs");
        return false;
    }
    // Opened for reading AND writing: then read() never returns end-of-file
    // when the last client or worker closes its side.
    requestFd = open(REQUEST_FIFO, O_RDWR | O_CLOEXEC);
    statusFd = open(STATUS_FIFO, O_RDWR | O_CLOEXEC);
    if (requestFd < 0 || statusFd < 0) {
        perror("Cannot open FIFOs");
        return false;
    }
    if (!stats.create(printerCount))
        logLine("shared memory is not available, statistics are off");

    loadQueue();

    pthread_mutex_lock(&queueLock);
    for (int i = 1; i <= printerCount; i++) {
        Printer printer = {};
        printer.id = i;
        printer.pid = -1;
        printer.pipeFd = -1;
        printers.push_back(printer);
    }
    for (int i = 0; i < printerCount; i++) {
        if (startWorker(printers[i]))
            sem_post(&freePrinters);        // one more free printer
    }
    updateQueueLength();
    pthread_mutex_unlock(&queueLock);

    // M4: three threads, the scheduler gets its own stack size.
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setstacksize(&attributes, SCHEDULER_STACK);
    pthread_create(&receiverThread, NULL, receiverStart, this);
    pthread_create(&statusReaderThread, NULL, statusReaderStart, this);
    pthread_create(&schedulerThread, &attributes, schedulerStart, this);
    pthread_attr_destroy(&attributes);

    logLine("started, pid " + to_string(getpid()) + ", algorithm " +
            (algorithm == ALGO_SJF ? "SJF" : "FCFS") + ", " +
            to_string(printerCount) + " printer(s)");
    return true;
}

// Main thread: waits for letters from the signal handler.
void Spooler::run()
{
    char letter;
    while (readFull(signalPipe[0], &letter, 1)) {
        if (letter == 'S')
            break;
        if (letter == 'C')
            reapWorkers();
        if (letter == 'P') {
            pthread_mutex_lock(&queueLock);
            paused = !paused;
            logLine(paused ? "queue paused" : "queue resumed");
            pthread_cond_signal(&queueChanged);
            pthread_mutex_unlock(&queueLock);
        }
    }
}

// Stops in a safe order: scheduler, workers, other threads, then save + clean.
void Spooler::shutdown()
{
    logLine("stopping");
    pthread_mutex_lock(&queueLock);
    stopping = true;
    pthread_cond_signal(&queueChanged);
    pthread_mutex_unlock(&queueLock);
    sem_post(&freePrinters);
    pthread_join(schedulerThread, NULL);    // no new jobs from here on

    stopWorkers();                          // they finish their current page

    // The workers are gone, so the stop message is the last one in the FIFO.
    StatusMsg lastStatus = {};
    lastStatus.type = STATUS_STOP;
    writeFull(statusFd, &lastStatus, sizeof(lastStatus));
    pthread_join(statusReaderThread, NULL);

    RequestMsg lastRequest = {};
    lastRequest.type = REQ_STOP;
    writeFull(requestFd, &lastRequest, sizeof(lastRequest));
    pthread_join(receiverThread, NULL);

    saveQueue();

    close(requestFd);
    close(statusFd);
    unlink(REQUEST_FIFO);
    unlink(STATUS_FIFO);
    stats.detach();
    StatsBoard::destroy();
    sem_destroy(&freePrinters);
    pthread_cond_destroy(&queueChanged);
    pthread_mutex_destroy(&queueLock);
    logLine("stopped, queue saved, FIFOs and shared memory removed");
}

// ---------------------------------------------------------------- M1 workers

// Creates the job pipe, forks, and execs ./printer_worker in the child.
bool Spooler::startWorker(Printer &printer)
{
    int jobPipe[2];
    if (pipe2(jobPipe, O_CLOEXEC) < 0)      // other workers must not inherit it
        return false;

    // Prepare all texts before fork(): the child may only call exec.
    string program = programFolder() + "/printer_worker";
    string id = to_string(printer.id);
    string speed = to_string(pageMs);

    pid_t pid = fork();
    if (pid < 0) {
        close(jobPipe[0]);
        close(jobPipe[1]);
        return false;
    }
    if (pid == 0) {
        dup2(jobPipe[0], STDIN_FILENO);     // worker reads jobs from stdin
        char *arguments[] = { (char *)"printer_worker", (char *)id.c_str(),
                              (char *)jamMode.c_str(), (char *)speed.c_str(),
                              NULL };
        execvp(program.c_str(), arguments);
        _exit(127);                         // only reached if exec failed
    }

    close(jobPipe[0]);
    printer.pid = pid;
    printer.pipeFd = jobPipe[1];
    printer.busy = false;
    printer.jobId = 0;
    printer.state = PRINTER_IDLE;
    printer.page = 0;
    printer.totalPages = 0;
    printer.paper = TRAY_SIZE;
    logLine("printer " + id + " started, pid " + to_string(pid));
    return true;
}

// Collects every dead worker, so that no zombie is left (SIGCHLD).
void Spooler::reapWorkers()
{
    pthread_mutex_lock(&queueLock);
    for (int i = 0; i < (int)printers.size(); i++) {
        int status = 0;
        if (printers[i].pid > 0 &&
            waitpid(printers[i].pid, &status, WNOHANG) == printers[i].pid)
            handleDeadWorker(printers[i], status);
    }
    pthread_mutex_unlock(&queueLock);
}

// Puts the dead worker's job back into the queue and starts a new worker.
void Spooler::handleDeadWorker(Printer &printer, int exitStatus)
{
    logLine("printer " + to_string(printer.id) + " (pid " +
            to_string(printer.pid) + ") died");
    bool wasBusy = printer.busy;
    close(printer.pipeFd);

    if (wasBusy) {
        Job *job = findJob(printer.jobId);
        if (job != NULL) {
            job->printerId = 0;
            job->pagesDone = 0;
            changeJobState(*job, JOB_QUEUED);
            logLine("job " + to_string(job->id) + " is back in the queue");
        }
        updateQueueLength();
    }

    bool execFailed = WIFEXITED(exitStatus) && WEXITSTATUS(exitStatus) == 127;
    if (execFailed || !startWorker(printer)) {
        printer.pid = -1;
        printer.pipeFd = -1;
        printer.busy = false;
        printer.state = PRINTER_OFFLINE;
        return;
    }
    if (wasBusy)
        sem_post(&freePrinters);            // the new worker is free again
    pthread_cond_signal(&queueChanged);
}

// Asks all workers to finish their page and exit, and waits for every one.
void Spooler::stopWorkers()
{
    for (int i = 0; i < (int)printers.size(); i++) {
        if (printers[i].pid > 0) {
            kill(printers[i].pid, SIGTERM);
            close(printers[i].pipeFd);
        }
    }
    for (int i = 0; i < (int)printers.size(); i++) {
        if (printers[i].pid <= 0)
            continue;
        int waited = 0;                     // milliseconds
        while (waitpid(printers[i].pid, NULL, WNOHANG) == 0) {
            if (waited > 5000 + pageMs) {   // not answering: force it
                kill(printers[i].pid, SIGKILL);
                waitpid(printers[i].pid, NULL, 0);
                break;
            }
            usleep(20 * 1000);
            waited += 20;
        }
        logLine("printer " + to_string(printers[i].id) + " stopped");
    }
}

// --------------------------------------------------------- M4 receiver thread

// Thread start function: calls the member function of the object.
void *Spooler::receiverStart(void *self)
{
    ((Spooler *)self)->receiverLoop();
    return NULL;
}

// Reads requests from the FIFO until the stop message arrives.
void Spooler::receiverLoop()
{
    RequestMsg request;
    while (readFull(requestFd, &request, sizeof(request))) {
        if (request.type == REQ_SUBMIT)
            addJob(request);
        if (request.type == REQ_CANCEL)
            cancelJob(request);
        if (request.type == REQ_LIST)
            sendList(request.clientPid);
        if (request.type == REQ_STOP) {
            pthread_mutex_lock(&queueLock);
            bool stopNow = stopping;
            pthread_mutex_unlock(&queueLock);
            if (stopNow)
                break;
        }
    }
}

// Sends messages to a client. A client that is gone or does not read must not
// block the spooler, so the FIFO is non-blocking and we give up after "retries".
static void sendReplies(int clientPid, const vector<ReplyMsg> &replies, int retries)
{
    int fd = open(replyFifoName(clientPid).c_str(),
                  O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return;                             // the client has already left
    for (int i = 0; i < (int)replies.size(); i++) {
        ssize_t n = write(fd, &replies[i], sizeof(ReplyMsg));
        while (n < 0 && errno == EAGAIN && retries > 0) {
            usleep(5000);                   // FIFO is full, wait for the client
            retries--;
            n = write(fd, &replies[i], sizeof(ReplyMsg));
        }
        if (n < 0)
            break;
    }
    close(fd);
}

// Fills a reply message with the data of one job.
static ReplyMsg makeJobReply(int type, const Job &job)
{
    ReplyMsg reply = {};
    reply.type = type;
    reply.requestNo = job.requestNo;
    reply.jobId = job.id;
    reply.state = job.state;
    reply.pages = job.totalPages;
    reply.pagesDone = job.pagesDone;
    reply.copies = job.copies;
    reply.priority = job.priority;
    reply.printerId = job.printerId;
    reply.waitTime = job.waitTime;
    copyText(reply.user, sizeof(reply.user), job.user);
    copyText(reply.title, sizeof(reply.title), job.title);
    return reply;
}

// Sends an error text to a client.
static void sendError(const RequestMsg &request, const string &text)
{
    ReplyMsg reply = {};
    reply.type = REPLY_ERROR;
    reply.requestNo = request.requestNo;
    reply.jobId = request.jobId;
    copyText(reply.title, sizeof(reply.title), text);
    sendReplies(request.clientPid, vector<ReplyMsg>(1, reply), 0);
}

// Checks a new job, gives it an ID and puts it into the queue.
void Spooler::addJob(const RequestMsg &request)
{
    if (request.pages < 1 || request.copies < 1 ||
        request.priority < 1 || request.priority > 3 ||
        access(request.path, R_OK) < 0) {
        sendError(request, "invalid job");
        return;
    }
    Job job;
    job.clientPid = request.clientPid;
    job.requestNo = request.requestNo;
    job.user = request.user;
    job.title = request.title;
    job.path = request.path;
    job.pages = request.pages;
    job.copies = request.copies;
    job.totalPages = request.pages * request.copies;
    job.priority = request.priority;
    job.state = JOB_QUEUED;
    job.printerId = 0;
    job.pagesDone = 0;
    job.submitTime = nowSeconds();
    job.waitTime = -1;

    pthread_mutex_lock(&queueLock);
    job.id = nextJobId;
    nextJobId++;
    jobs.push_back(job);
    logLine("job " + to_string(job.id) + " queued: " + job.title + ", " +
            to_string(job.totalPages) + " page(s), user " + job.user);
    changeJobState(jobs.back(), JOB_QUEUED);    // tells the client its job ID
    forgetOldJobs();
    updateQueueLength();
    pthread_cond_signal(&queueChanged);
    pthread_mutex_unlock(&queueLock);
}

// Cancels a job that is still waiting in the queue.
void Spooler::cancelJob(const RequestMsg &request)
{
    string error = "";
    pthread_mutex_lock(&queueLock);
    Job *job = findJob(request.jobId);
    if (job == NULL) {
        error = "no such job";
    } else if (job->state != JOB_QUEUED) {
        error = "only queued jobs can be cancelled";
    } else {
        changeJobState(*job, JOB_CANCELLED);
        unlink(job->path.c_str());
        updateQueueLength();
        logLine("job " + to_string(job->id) + " cancelled");
        if (job->clientPid != request.clientPid) {  // answer who asked, too
            ReplyMsg reply = makeJobReply(REPLY_STATUS, *job);
            reply.requestNo = request.requestNo;
            sendReplies(request.clientPid, vector<ReplyMsg>(1, reply), 0);
        }
    }
    pthread_mutex_unlock(&queueLock);
    if (error != "")
        sendError(request, error);
}

// Sends all jobs and printers to one client. The list is copied while holding
// the mutex and sent afterwards, so a slow client cannot block the queue.
void Spooler::sendList(int clientPid)
{
    vector<ReplyMsg> replies;
    ReplyMsg info = {};
    info.type = REPLY_LIST_BEGIN;
    info.pid = getpid();
    info.algorithm = algorithm;

    pthread_mutex_lock(&queueLock);
    info.paused = paused;
    replies.push_back(info);
    for (int i = 0; i < (int)jobs.size(); i++)
        replies.push_back(makeJobReply(REPLY_LIST_JOB, jobs[i]));
    for (int i = 0; i < (int)printers.size(); i++) {
        ReplyMsg reply = {};
        reply.type = REPLY_LIST_PRINTER;
        reply.printerId = printers[i].id;
        reply.pid = printers[i].pid;
        reply.state = printers[i].state;
        reply.jobId = printers[i].jobId;
        reply.pagesDone = printers[i].page;
        reply.pages = printers[i].totalPages;
        reply.paper = printers[i].paper;
        Job *job = findJob(printers[i].jobId);
        if (job != NULL)
            copyText(reply.title, sizeof(reply.title), job->title);
        replies.push_back(reply);
    }
    pthread_mutex_unlock(&queueLock);

    ReplyMsg end = {};
    end.type = REPLY_LIST_END;
    replies.push_back(end);
    sendReplies(clientPid, replies, 40);
}

// -------------------------------------------------------- M4 scheduler thread

// Thread start function: calls the member function of the object.
void *Spooler::schedulerStart(void *self)
{
    ((Spooler *)self)->schedulerLoop();
    return NULL;
}

// M5: waits for a free printer (semaphore), then for a job (mutex + condition).
void Spooler::schedulerLoop()
{
    while (true) {
        while (sem_wait(&freePrinters) < 0) {
            // interrupted by a signal, wait again
        }
        pthread_mutex_lock(&queueLock);
        int next = pickNextJob(jobs, algorithm);
        while (!stopping && (paused || next < 0)) {
            pthread_cond_wait(&queueChanged, &queueLock);
            next = pickNextJob(jobs, algorithm);
        }
        if (stopping) {
            pthread_mutex_unlock(&queueLock);
            break;
        }
        sendJobToPrinter(jobs[next]);
        pthread_mutex_unlock(&queueLock);
    }
}

// Writes the job into the pipe of a free printer (M2: spooler -> worker).
void Spooler::sendJobToPrinter(Job &job)
{
    for (int i = 0; i < (int)printers.size(); i++) {
        Printer &printer = printers[i];
        if (printer.busy || printer.pid < 0)
            continue;

        JobMsg message = {};
        message.jobId = job.id;
        message.pages = job.pages;
        message.copies = job.copies;
        copyText(message.title, sizeof(message.title), job.title);
        copyText(message.path, sizeof(message.path), job.path);
        // If the worker has just died, SIGCHLD puts the job back in the queue.
        writeFull(printer.pipeFd, &message, sizeof(message));

        printer.busy = true;
        printer.jobId = job.id;
        job.printerId = printer.id;
        if (job.waitTime < 0) {             // count only the first start
            job.waitTime = nowSeconds() - job.submitTime;
            stats.addWaitingTime(job.waitTime);
        }
        logLine("job " + to_string(job.id) + " (" + to_string(job.totalPages) +
                " pages) -> printer " + to_string(printer.id));
        changeJobState(job, JOB_PRINTING);
        updateQueueLength();
        return;
    }
}

// ---------------------------------------------------- M4 status-reader thread

// Thread start function: calls the member function of the object.
void *Spooler::statusReaderStart(void *self)
{
    ((Spooler *)self)->statusReaderLoop();
    return NULL;
}

// Reads worker messages from the FIFO until the stop message arrives.
void Spooler::statusReaderLoop()
{
    StatusMsg status;
    while (readFull(statusFd, &status, sizeof(status))) {
        if (status.type == STATUS_STOP)
            break;
        pthread_mutex_lock(&queueLock);
        handleStatus(status);
        pthread_mutex_unlock(&queueLock);
    }
}

// Updates the printer and its job after one worker message.
void Spooler::handleStatus(const StatusMsg &status)
{
    if (status.printerId < 1 || status.printerId > (int)printers.size())
        return;
    Printer &printer = printers[status.printerId - 1];
    Job *job = findJob(status.jobId);

    if (status.workerPid != printer.pid) {
        // Old message of a dead worker. If that worker had finished the job
        // just before it died, the job must not be printed a second time.
        if (status.type == STATUS_FINISHED && job != NULL && job->state == JOB_QUEUED) {
            job->pagesDone = status.page;
            changeJobState(*job, JOB_DONE);
            unlink(job->path.c_str());
            updateQueueLength();
        }
        return;
    }

    printer.state = status.state;
    printer.page = status.page;
    printer.totalPages = status.totalPages;
    printer.paper = status.paper;
    if (!printer.busy || job == NULL || job->id != printer.jobId)
        return;

    job->pagesDone = status.page;
    job->totalPages = status.totalPages;
    if (status.type == STATUS_FINISHED) {
        changeJobState(*job, JOB_DONE);
        unlink(job->path.c_str());          // the spool copy is not needed now
        logLine("job " + to_string(job->id) + " done on printer " +
                to_string(printer.id));
        printer.busy = false;
        printer.jobId = 0;
        sem_post(&freePrinters);            // M5: one more free printer
        return;
    }
    if (status.state == PRINTER_JAMMED && job->state != JOB_JAMMED)
        changeJobState(*job, JOB_JAMMED);
    if (status.state == PRINTER_NO_PAPER && job->state != JOB_NO_PAPER)
        changeJobState(*job, JOB_NO_PAPER);
    if (status.state == PRINTER_PRINTING && job->state != JOB_PRINTING)
        changeJobState(*job, JOB_PRINTING);
}

// -------------------------------------------------------------------- helpers

// Changes the state of a job and tells the client that submitted it.
void Spooler::changeJobState(Job &job, int state)
{
    job.state = state;
    sendReplies(job.clientPid, vector<ReplyMsg>(1, makeJobReply(REPLY_STATUS, job)), 0);
}

// Returns the job with this ID, or NULL.
Job *Spooler::findJob(int id)
{
    for (int i = 0; i < (int)jobs.size(); i++) {
        if (jobs[i].id == id)
            return &jobs[i];
    }
    return NULL;
}

// Counts the waiting jobs and writes the number into shared memory.
void Spooler::updateQueueLength()
{
    int waiting = 0;
    for (int i = 0; i < (int)jobs.size(); i++) {
        if (jobs[i].state == JOB_QUEUED)
            waiting++;
    }
    stats.setQueueLength(waiting);
}

// Removes the oldest finished jobs, so that the list does not grow forever.
void Spooler::forgetOldJobs()
{
    int finished = 0;
    for (int i = 0; i < (int)jobs.size(); i++) {
        if (jobs[i].state == JOB_DONE || jobs[i].state == JOB_CANCELLED)
            finished++;
    }
    for (int i = 0; i < (int)jobs.size() && finished > MAX_FINISHED; i++) {
        if (jobs[i].state == JOB_DONE || jobs[i].state == JOB_CANCELLED) {
            jobs.erase(jobs.begin() + i);
            i--;
            finished--;
        }
    }
}

// --------------------------------------------------------------- saved queue

// Writes all unfinished jobs to disk, one line per job, fields split by tabs.
void Spooler::saveQueue()
{
    ofstream file(QUEUE_FILE);
    file.precision(15);
    file << nextJobId << "\n";
    int saved = 0;
    for (int i = 0; i < (int)jobs.size(); i++) {
        const Job &job = jobs[i];
        if (job.state == JOB_DONE || job.state == JOB_CANCELLED)
            continue;
        file << job.id << "\t" << job.clientPid << "\t" << job.requestNo << "\t"
             << job.pages << "\t" << job.copies << "\t" << job.priority << "\t"
             << job.submitTime << "\t" << job.user << "\t" << job.path << "\t"
             << job.title << "\n";
        saved++;
    }
    file.close();
    if (!file)
        logLine("ERROR: the queue could not be saved");
    logLine(to_string(saved) + " unfinished job(s) saved to " + QUEUE_FILE);
}

// Reads the saved queue. The file is deleted afterwards, so old jobs cannot
// come back a second time if the spooler is killed later.
void Spooler::loadQueue()
{
    ifstream file(QUEUE_FILE);
    if (!file)
        return;
    string line;
    if (getline(file, line))
        nextJobId = max(1, atoi(line.c_str()));

    while (getline(file, line)) {
        stringstream fields(line);
        Job job;
        fields >> job.id >> job.clientPid >> job.requestNo >> job.pages
               >> job.copies >> job.priority >> job.submitTime;
        if (!fields)
            continue;
        fields.ignore();                    // skip the tab before the texts
        getline(fields, job.user, '\t');
        getline(fields, job.path, '\t');
        getline(fields, job.title);
        if (access(job.path.c_str(), R_OK) < 0)
            continue;
        job.totalPages = job.pages * job.copies;
        job.state = JOB_QUEUED;
        job.printerId = 0;
        job.pagesDone = 0;
        job.waitTime = -1;
        jobs.push_back(job);
    }
    file.close();
    unlink(QUEUE_FILE);
    logLine(to_string(jobs.size()) + " job(s) reloaded from the saved queue");
}
