// job_client.h - submits, lists and cancels jobs. The console program and the
// Qt window both use this class.
#ifndef JOB_CLIENT_H
#define JOB_CLIENT_H

#include "../app/protocol.h"

#include <pthread.h>
#include <queue>
#include <semaphore.h>
#include <string>
#include <vector>

using namespace std;

const int MAX_PARALLEL_COPIES = 3;      // start value of the copy semaphore

// One job submitted by this client ("my jobs").
struct HistoryItem {
    int    requestNo;       // our own number, known before the job ID
    int    jobId;           // 0 until the spooler answers
    string file;
    string type;
    int    pages;
    int    copies;
    int    priority;
    int    state;           // JobState
    string note;            // reason if the job was rejected
};

class JobClient;

// Work order for one copy thread.
struct CopyTask {
    JobClient *client;
    pthread_t  thread;
    bool       started;     // the thread was created
    bool       done;        // the thread is finished, protected by taskLock
    bool       ok;          // the copy worked
    string     source;
    RequestMsg request;     // filled by the thread, sent by sendFinishedCopies()
};

class JobClient {
public:
    JobClient();
    bool start(bool printUpdates);
    void stop();

    void submitFiles(const vector<string> &files, int copies, int priority);
    bool sendFinishedCopies();      // returns true while copies are still open
    bool requestList();
    bool cancelJob(int jobId);

    bool getReply(ReplyMsg &reply); // takes one message out of the queue
    vector<HistoryItem> getHistory();

private:
    static void *copyStart(void *task);
    static void *listenerStart(void *self);
    void copyOneFile(CopyTask *task);
    void listenerLoop();
    void updateHistory(const ReplyMsg &reply);
    void setHistoryState(int requestNo, int state, const string &note);
    bool sendRequest(const RequestMsg &request, bool &tryAgain);

    vector<CopyTask *> tasks;           // in the order of submission
    pthread_mutex_t    taskLock;
    sem_t              copySlots;       // only 3 threads copy at the same time

    vector<HistoryItem> history;
    pthread_mutex_t     historyLock;

    queue<ReplyMsg>    replies;         // thread-safe queue: listener -> GUI
    pthread_mutex_t    repliesLock;

    sem_t  listenerDone;                // posted when the listener has finished
    int    replyFd;
    int    nextRequestNo;
    bool   printUpdates;
};

#endif
