// spooler.h - the spooler daemon: receives, queues and dispatches print jobs.
#ifndef SPOOLER_H
#define SPOOLER_H

#include "../app/protocol.h"
#include "../extra-feature/stats_board.h"
#include "scheduler.h"

#include <pthread.h>
#include <semaphore.h>
#include <vector>

// What the spooler knows about one printer worker process.
struct Printer {
    int   id;               // 1, 2, 3 ...
    pid_t pid;              // worker process, -1 = not running
    int   pipeFd;           // write end of this printer's job pipe
    bool  busy;             // has a job that is not finished
    int   jobId;
    int   state;            // PrinterStateName
    int   page;
    int   totalPages;
    int   paper;
};

class Spooler {
public:
    Spooler(int algorithm, int printerCount, string jamMode, int pageMs);
    bool start();
    void run();             // main thread: handles signals until told to stop
    void shutdown();

private:
    // thread start functions and the loops they run
    static void *receiverStart(void *self);
    static void *schedulerStart(void *self);
    static void *statusReaderStart(void *self);
    void receiverLoop();
    void schedulerLoop();
    void statusReaderLoop();

    // receiver
    void addJob(const RequestMsg &request);
    void cancelJob(const RequestMsg &request);
    void sendList(int clientPid);

    // workers
    bool startWorker(Printer &printer);
    void reapWorkers();
    void handleDeadWorker(Printer &printer, int exitStatus);
    void stopWorkers();

    // helpers, called with queueLock held
    void sendJobToPrinter(Job &job);
    void handleStatus(const StatusMsg &status);
    void changeJobState(Job &job, int state);
    Job *findJob(int id);
    void updateQueueLength();
    void forgetOldJobs();

    // saved queue
    void saveQueue();
    void loadQueue();

    int    algorithm;
    int    printerCount;
    string jamMode;         // "resume" or "restart", passed to the workers
    int    pageMs;          // printing time of one page in milliseconds

    vector<Job>     jobs;       // protected by queueLock
    vector<Printer> printers;   // protected by queueLock
    int             nextJobId;  // protected by queueLock
    bool            paused;     // protected by queueLock
    bool            stopping;   // protected by queueLock

    pthread_mutex_t queueLock;
    pthread_cond_t  queueChanged;   // wakes the scheduler when a job arrives
    sem_t           freePrinters;   // value = number of printers without a job

    pthread_t receiverThread;
    pthread_t schedulerThread;
    pthread_t statusReaderThread;

    int requestFd;
    int statusFd;
    StatsBoard stats;
};

#endif
