// scheduler.cpp - FCFS and Shortest-Job-First (M6).
#include "scheduler.h"

using namespace std;

// Returns true if job a must be printed before job b.
// A higher priority always goes first. Jobs with the same priority are ordered
// by the algorithm: FCFS = smaller ID, SJF = fewer pages (then smaller ID).
static bool comesBefore(const Job &a, const Job &b, int algorithm)
{
    if (a.priority != b.priority)
        return a.priority > b.priority;
    if (algorithm == ALGO_SJF && a.totalPages != b.totalPages)
        return a.totalPages < b.totalPages;
    return a.id < b.id;
}

// Returns the index of the queued job that should be printed next, or -1.
int pickNextJob(const vector<Job> &jobs, int algorithm)
{
    int best = -1;
    for (int i = 0; i < (int)jobs.size(); i++) {
        if (jobs[i].state != JOB_QUEUED)
            continue;
        if (best == -1 || comesBefore(jobs[i], jobs[best], algorithm))
            best = i;
    }
    return best;
}
