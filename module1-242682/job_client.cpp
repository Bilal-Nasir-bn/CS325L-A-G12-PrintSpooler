// job_client.cpp - the client side of the print system (Module 1).
//
// Copy threads    : one per file; count pages, find the type, copy the file
// Listener thread : detached; reads answers from /tmp/spool_reply_<pid>
#include "job_client.h"
#include "file_copy.h"
#include "file_info.h"

#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <iostream>
#include <pwd.h>
#include <unistd.h>

using namespace std;

// Returns the login name of the user.
static string userName()
{
    struct passwd *entry = getpwuid(getuid());
    if (entry != NULL)
        return entry->pw_name;
    return "user";
}

// Returns the file name without its folder. Control characters are replaced,
// because the spooler saves the name in a text file.
static string baseName(const string &path)
{
    string name = path.substr(path.rfind('/') + 1);
    for (size_t i = 0; i < name.size(); i++) {
        if (name[i] >= 0 && name[i] < 32)
            name[i] = '_';
    }
    return name;
}

// Prepares the locks; the copy semaphore starts with 3 free places.
JobClient::JobClient()
{
    replyFd = -1;
    nextRequestNo = 1;
    printUpdates = false;
    pthread_mutex_init(&taskLock, NULL);
    pthread_mutex_init(&historyLock, NULL);
    pthread_mutex_init(&repliesLock, NULL);
    sem_init(&copySlots, 0, MAX_PARALLEL_COPIES);
    sem_init(&listenerDone, 0, 0);
}

// Creates the reply FIFO and starts the detached listener thread.
bool JobClient::start(bool printUpdates)
{
    this->printUpdates = printUpdates;
    string name = replyFifoName(getpid());
    if (!createFolders() || !createFifo(name.c_str()))
        return false;
    // Read + write, so read() does not see end-of-file between two messages.
    replyFd = open(name.c_str(), O_RDWR | O_CLOEXEC);
    if (replyFd < 0) {
        unlink(name.c_str());
        return false;
    }

    // M4: the listener runs until the end and nobody joins it: detached.
    pthread_t listener;
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
    int error = pthread_create(&listener, &attributes, listenerStart, this);
    pthread_attr_destroy(&attributes);
    if (error != 0) {
        close(replyFd);
        replyFd = -1;
        unlink(name.c_str());
        return false;
    }
    return true;
}

// Joins the copy threads, drops jobs that were not sent, removes the FIFO.
void JobClient::stop()
{
    clientStopRequested = 1;                // copy threads give up quickly
    for (int i = 0; i < (int)tasks.size(); i++) {
        if (tasks[i]->started)
            pthread_join(tasks[i]->thread, NULL);
        if (tasks[i]->ok)
            unlink(tasks[i]->request.path); // copied but never sent: drop it
        delete tasks[i];
    }
    tasks.clear();

    if (replyFd >= 0) {
        ReplyMsg last = {};
        last.type = REPLY_STOP;
        writeFull(replyFd, &last, sizeof(last));
        while (sem_wait(&listenerDone) < 0 && errno == EINTR) {
            // interrupted by a signal, wait again
        }
        close(replyFd);
        replyFd = -1;
        unlink(replyFifoName(getpid()).c_str());
    }
}

// --------------------------------------------------------------- submit a job

// Starts one copy thread per file and returns at once, so the GUI never waits.
void JobClient::submitFiles(const vector<string> &files, int copies, int priority)
{
    string user = userName();
    for (int i = 0; i < (int)files.size(); i++) {
        CopyTask *task = new CopyTask();
        task->client = this;
        task->source = files[i];
        task->done = false;
        task->ok = false;
        task->request.type = REQ_SUBMIT;
        task->request.clientPid = getpid();
        task->request.requestNo = nextRequestNo;
        task->request.copies = copies;
        task->request.priority = priority;
        copyText(task->request.user, sizeof(task->request.user), user);
        copyText(task->request.title, sizeof(task->request.title), baseName(files[i]));
        copyText(task->request.path, sizeof(task->request.path),
                 string(SPOOL_DIR) + "/job_" + to_string(getpid()) + "_" +
                 to_string(nextRequestNo) + "_" + to_string((long)nowSeconds()) +
                 ".spool");

        HistoryItem item;
        item.requestNo = nextRequestNo;
        item.jobId = 0;
        item.file = task->request.title;
        item.pages = 0;
        item.copies = copies;
        item.priority = priority;
        item.state = JOB_COPYING;
        pthread_mutex_lock(&historyLock);
        history.push_back(item);
        pthread_mutex_unlock(&historyLock);

        nextRequestNo++;
        task->started = pthread_create(&task->thread, NULL, copyStart, task) == 0;
        if (!task->started) {
            setHistoryState(item.requestNo, JOB_REJECTED, "cannot start a thread");
            task->done = true;
        }
        tasks.push_back(task);
    }
}

// Thread start function of a copy thread.
void *JobClient::copyStart(void *task)
{
    CopyTask *copyTask = (CopyTask *)task;
    copyTask->client->copyOneFile(copyTask);
    return NULL;
}

// Copy thread: counts the pages, finds the type, copies the file (M1, M4, M5).
void JobClient::copyOneFile(CopyTask *task)
{
    while (sem_wait(&copySlots) < 0 && errno == EINTR) {
        // interrupted by a signal, wait again
    }

    string error = "";
    int pages = 0;
    string type = "";
    if (clientStopRequested != 0)
        error = "interrupted";
    else if (access(task->source.c_str(), R_OK) < 0)
        error = "cannot read the file";
    if (error == "") {
        type = findFileType(task->source);
        pages = countPages(task->source);
        if (pages < 1)
            error = "cannot count the pages";
        else if (type.find("text") == string::npos &&
                 type.find("empty") == string::npos)
            error = "not a text file";
    }
    if (error == "" && !copyFile(task->source, task->request.path, COPY_READ_WRITE))
        error = clientStopRequested != 0 ? "interrupted" : "copy failed";

    sem_post(&copySlots);

    task->request.pages = pages;
    pthread_mutex_lock(&historyLock);
    for (int i = 0; i < (int)history.size(); i++) {
        if (history[i].requestNo == task->request.requestNo) {
            history[i].pages = pages * task->request.copies;
            history[i].type = type;
        }
    }
    pthread_mutex_unlock(&historyLock);
    if (error != "")
        setHistoryState(task->request.requestNo, JOB_REJECTED, error);

    pthread_mutex_lock(&taskLock);
    task->ok = (error == "");
    task->done = true;
    pthread_mutex_unlock(&taskLock);
}

// Sends the requests of finished copies, in the order of submission, so that
// job IDs follow that order. It never waits: the GUI calls it from a timer.
bool JobClient::sendFinishedCopies()
{
    while (!tasks.empty() && clientStopRequested == 0) {
        CopyTask *task = tasks[0];
        pthread_mutex_lock(&taskLock);
        bool done = task->done;
        pthread_mutex_unlock(&taskLock);
        if (!done)
            break;                          // this one is still copying

        if (task->ok) {
            setHistoryState(task->request.requestNo, JOB_SENT, "");
            bool tryAgain = false;
            if (!sendRequest(task->request, tryAgain)) {
                if (tryAgain)
                    break;                  // FIFO is full, try again later
                unlink(task->request.path);
                setHistoryState(task->request.requestNo, JOB_REJECTED,
                                "spooler is not running");
            }
        }
        if (task->started)
            pthread_join(task->thread, NULL);
        delete task;
        tasks.erase(tasks.begin());
    }
    return !tasks.empty();
}

// Writes one request into the FIFO /tmp/spool_req. The message is smaller than
// PIPE_BUF, so it is written completely or not at all: never half a job.
bool JobClient::sendRequest(const RequestMsg &request, bool &tryAgain)
{
    tryAgain = false;
    int fd = open(REQUEST_FIFO, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return false;                       // nobody reads: no spooler
    ssize_t n = write(fd, &request, sizeof(request));
    if (n < 0 && errno == EAGAIN)
        tryAgain = true;
    close(fd);
    return n == (ssize_t)sizeof(request);
}

// ------------------------------------------------------------ list and cancel

// Asks the spooler for all jobs and printers; the answer comes to the listener.
bool JobClient::requestList()
{
    RequestMsg request = {};
    request.type = REQ_LIST;
    request.clientPid = getpid();
    bool tryAgain;
    return sendRequest(request, tryAgain);
}

// Asks the spooler to cancel one queued job.
bool JobClient::cancelJob(int jobId)
{
    RequestMsg request = {};
    request.type = REQ_CANCEL;
    request.clientPid = getpid();
    request.jobId = jobId;
    bool tryAgain;
    return sendRequest(request, tryAgain);
}

// ------------------------------------------------------------ listener thread

// Thread start function of the listener.
void *JobClient::listenerStart(void *self)
{
    ((JobClient *)self)->listenerLoop();
    return NULL;
}

// Reads every answer, updates "my jobs" and puts the message into the queue.
void JobClient::listenerLoop()
{
    ReplyMsg reply;
    while (readFull(replyFd, &reply, sizeof(reply)) && reply.type != REPLY_STOP) {
        if (reply.type == REPLY_STATUS || reply.type == REPLY_ERROR)
            updateHistory(reply);
        pthread_mutex_lock(&repliesLock);
        replies.push(reply);
        pthread_mutex_unlock(&repliesLock);
    }
    sem_post(&listenerDone);                // stop() may close the FIFO now
}

// Stores a new job ID or state, and prints it in the console program.
void JobClient::updateHistory(const ReplyMsg &reply)
{
    pthread_mutex_lock(&historyLock);
    for (int i = 0; i < (int)history.size(); i++) {
        HistoryItem &item = history[i];
        bool sameJob = reply.jobId != 0 && item.jobId == reply.jobId;
        bool sameRequest = item.jobId == 0 && item.requestNo == reply.requestNo;
        if (!sameJob && !sameRequest)
            continue;
        if (reply.type == REPLY_STATUS) {
            item.jobId = reply.jobId;
            item.state = reply.state;
            item.pages = reply.pages;
        } else if (sameRequest) {
            item.state = JOB_REJECTED;
            item.note = reply.title;
        }
    }
    pthread_mutex_unlock(&historyLock);

    if (printUpdates) {
        string line;
        if (reply.type == REPLY_STATUS)
            line = "job " + to_string(reply.jobId) + " (" + reply.title + "): " +
                   jobStateText(reply.state) + "\n";
        else
            line = string("error: ") + reply.title + "\n";
        writeFull(STDOUT_FILENO, line.c_str(), line.size());
    }
}

// Changes the state of one entry in the job history.
void JobClient::setHistoryState(int requestNo, int state, const string &note)
{
    pthread_mutex_lock(&historyLock);
    for (int i = 0; i < (int)history.size(); i++) {
        if (history[i].requestNo == requestNo) {
            history[i].state = state;
            history[i].note = note;
        }
    }
    pthread_mutex_unlock(&historyLock);
}

// Takes the oldest message out of the thread-safe queue, if there is one.
bool JobClient::getReply(ReplyMsg &reply)
{
    bool found = false;
    pthread_mutex_lock(&repliesLock);
    if (!replies.empty()) {
        reply = replies.front();
        replies.pop();
        found = true;
    }
    pthread_mutex_unlock(&repliesLock);
    return found;
}

// Returns a copy of "my jobs", so the caller needs no lock.
vector<HistoryItem> JobClient::getHistory()
{
    pthread_mutex_lock(&historyLock);
    vector<HistoryItem> copy = history;
    pthread_mutex_unlock(&historyLock);
    return copy;
}
