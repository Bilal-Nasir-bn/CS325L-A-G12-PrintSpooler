// stats_board.h - Live Statistics Board in POSIX shared memory.
//
// One shared memory segment holds all counters. A named semaphore with value 1
// protects it, because the processes that use it are not related by threads.
#ifndef STATS_BOARD_H
#define STATS_BOARD_H

#include "../app/protocol.h"
#include <semaphore.h>

const char STATS_SHM_NAME[] = "/print_spooler_stats";
const char STATS_SEM_NAME[] = "/print_spooler_stats_sem";

// Counters of one printer, written by Member 3 (worker).
struct PrinterStats {
    int pagesPrinted;
    int jams;
    int refills;
};

// Everything that is stored in the shared memory segment.
struct StatsData {
    int    queueLength;     // Member 2 (spooler)
    int    jobsStarted;     // Member 2
    double totalWait;       // Member 2, seconds
    double lastWait;        // Member 2, seconds
    int    printerCount;
    PrinterStats printers[MAX_PRINTERS];
};

class StatsBoard {
public:
    StatsBoard();
    ~StatsBoard();

    // Member 2: creates and removes the segment, writes queue and wait times.
    bool create(int printerCount);
    static void destroy();
    void setQueueLength(int length);
    void addWaitingTime(double seconds);

    // Member 3: writes the counters of one printer.
    void addPage(int printerId);
    void addJam(int printerId);
    void addRefill(int printerId);

    // Member 1: the Stats tab reads and resets the counters.
    bool attach();
    void detach();
    bool readAll(StatsData &copy);
    void resetCounters();

private:
    void lock();
    void unlock();

    StatsData *shared;      // the mapped memory, or NULL
    sem_t     *guard;       // the named semaphore, or NULL
};

#endif
