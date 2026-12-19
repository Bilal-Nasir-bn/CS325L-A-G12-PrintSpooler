// stats_board.cpp - shared memory (shm_open + mmap) guarded by a named semaphore.
#include "stats_board.h"

#include <cerrno>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

using namespace std;

// Starts with nothing attached.
StatsBoard::StatsBoard()
{
    shared = NULL;
    guard = NULL;
}

// Detaches when the object goes away.
StatsBoard::~StatsBoard()
{
    detach();
}

// Spooler only: creates a new, zeroed segment and its semaphore.
// The semaphore is created last, so whoever can open it finds a ready segment.
bool StatsBoard::create(int printerCount)
{
    destroy();

    int fd = shm_open(STATS_SHM_NAME, O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd < 0)
        return false;
    if (ftruncate(fd, sizeof(StatsData)) < 0) {
        close(fd);
        return false;
    }
    void *memory = mmap(NULL, sizeof(StatsData), PROT_READ | PROT_WRITE,
                        MAP_SHARED, fd, 0);
    close(fd);                      // the mapping stays valid after close
    if (memory == MAP_FAILED)
        return false;

    shared = (StatsData *)memory;
    memset(shared, 0, sizeof(StatsData));
    shared->printerCount = printerCount;

    guard = sem_open(STATS_SEM_NAME, O_CREAT | O_EXCL, 0600, 1);
    if (guard == SEM_FAILED) {
        guard = NULL;
        detach();
        return false;
    }
    return true;
}

// Removes the segment and the semaphore from the system.
void StatsBoard::destroy()
{
    shm_unlink(STATS_SHM_NAME);
    sem_unlink(STATS_SEM_NAME);
}

// Connects to a segment that the spooler has already created.
bool StatsBoard::attach()
{
    detach();

    guard = sem_open(STATS_SEM_NAME, 0);
    if (guard == SEM_FAILED) {
        guard = NULL;
        return false;
    }
    int fd = shm_open(STATS_SHM_NAME, O_RDWR, 0600);
    if (fd < 0) {
        detach();
        return false;
    }
    void *memory = mmap(NULL, sizeof(StatsData), PROT_READ | PROT_WRITE,
                        MAP_SHARED, fd, 0);
    close(fd);
    if (memory == MAP_FAILED) {
        detach();
        return false;
    }
    shared = (StatsData *)memory;
    return true;
}

// Unmaps the memory and closes the semaphore (does not delete them).
void StatsBoard::detach()
{
    if (shared != NULL)
        munmap(shared, sizeof(StatsData));
    if (guard != NULL)
        sem_close(guard);
    shared = NULL;
    guard = NULL;
}

// Takes the semaphore. If a process was killed with -9 while holding it, we
// would wait forever, so after 1 second we carry on; the sem_post() in unlock()
// then brings the value back to 1.
void StatsBoard::lock()
{
    struct timespec limit;
    clock_gettime(CLOCK_REALTIME, &limit);
    limit.tv_sec += 1;
    while (sem_timedwait(guard, &limit) < 0 && errno == EINTR) {
        // interrupted by a signal, wait again
    }
}

// Gives the semaphore back.
void StatsBoard::unlock()
{
    sem_post(guard);
}

// Member 2: stores how many jobs are waiting.
void StatsBoard::setQueueLength(int length)
{
    if (shared == NULL)
        return;
    lock();
    shared->queueLength = length;
    unlock();
}

// Member 2: adds the waiting time of a job that has just started.
void StatsBoard::addWaitingTime(double seconds)
{
    if (shared == NULL)
        return;
    lock();
    shared->jobsStarted++;
    shared->totalWait += seconds;
    shared->lastWait = seconds;
    unlock();
}

// Member 3: counts one printed page.
void StatsBoard::addPage(int printerId)
{
    if (shared == NULL)
        return;
    lock();
    shared->printers[printerId - 1].pagesPrinted++;
    unlock();
}

// Member 3: counts one paper jam.
void StatsBoard::addJam(int printerId)
{
    if (shared == NULL)
        return;
    lock();
    shared->printers[printerId - 1].jams++;
    unlock();
}

// Member 3: counts one paper refill.
void StatsBoard::addRefill(int printerId)
{
    if (shared == NULL)
        return;
    lock();
    shared->printers[printerId - 1].refills++;
    unlock();
}

// Member 1: copies all values out while holding the semaphore.
bool StatsBoard::readAll(StatsData &copy)
{
    if (shared == NULL)
        return false;
    lock();
    copy = *shared;
    unlock();
    return true;
}

// Member 1: sets all counters to zero. The queue length stays, because it is
// the current number of waiting jobs and not a counter.
void StatsBoard::resetCounters()
{
    if (shared == NULL)
        return;
    lock();
    shared->jobsStarted = 0;
    shared->totalWait = 0;
    shared->lastWait = 0;
    memset(shared->printers, 0, sizeof(shared->printers));
    unlock();
}
