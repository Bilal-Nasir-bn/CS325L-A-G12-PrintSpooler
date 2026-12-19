// scheduler.h - the job record and the two scheduling algorithms (M6).
#ifndef SCHEDULER_H
#define SCHEDULER_H

#include "../app/protocol.h"
#include <vector>

// One print job inside the spooler.
struct Job {
    int    id;
    int    clientPid;       // who gets the status changes
    int    requestNo;
    string user;
    string title;
    string path;            // file inside the spool folder
    int    pages;           // pages in one copy
    int    copies;
    int    priority;        // 1 = low, 2 = normal, 3 = high
    int    state;           // JobState
    int    printerId;       // 0 = none
    int    pagesDone;
    int    totalPages;      // pages * copies
    double submitTime;
    double waitTime;        // seconds until printing started, -1 = waiting
};

int pickNextJob(const vector<Job> &jobs, int algorithm);

#endif
