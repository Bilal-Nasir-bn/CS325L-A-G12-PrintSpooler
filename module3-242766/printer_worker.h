// printer_worker.h - one simulated printer, running as its own process.
#ifndef PRINTER_WORKER_H
#define PRINTER_WORKER_H

#include "../app/protocol.h"
#include "../extra-feature/stats_board.h"

#include <pthread.h>
#include <semaphore.h>

// State of the printer. Both threads and the main thread use it, so every
// access is protected by the mutex stateLock (M5).
struct PrinterState {
    int  jobId;             // 0 = no job
    int  page;              // last finished page
    int  totalPages;
    bool jammed;            // paper is stuck right now
    bool jamHappened;       // a jam has destroyed the page being printed
    bool noPaper;           // waiting for a refill
    bool stopping;
};

class PrinterWorker {
public:
    PrinterWorker(int id, int jamMode, int pageMs);
    bool start();
    void run();             // main thread: handles signals until told to stop
    void shutdown();

private:
    static void *printStart(void *self);
    static void *heartbeatStart(void *self);
    void printLoop();
    void heartbeatLoop();

    void printJob(const JobMsg &job);
    bool takeSheet();
    bool feedPage();
    bool waitUntilJamCleared();

    void toggleJam();
    void refillTray();
    bool isStopping();
    int  currentState();            // called with stateLock held
    void sendStatus(int type);      // called with stateLock held

    int id;
    int jamMode;                    // JAM_RESTART or JAM_RESUME
    int pageMs;
    int statusFd;

    PrinterState    state;
    pthread_mutex_t stateLock;
    sem_t           paper;          // value = sheets left in the tray (M5)

    pthread_t printThread;
    pthread_t heartbeatThread;
    StatsBoard stats;
};

#endif
