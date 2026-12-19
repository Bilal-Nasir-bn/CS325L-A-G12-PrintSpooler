// sched_experiment.cpp - FCFS vs SJF: number of jobs vs average waiting time.
//
// It uses the same pickNextJob() as the real spooler, but a simulated clock, so
// that hours of printing take no time. One printer, 1 second per page, all jobs
// arrive together, 1-20 pages each. Every point is the average of 50 job sets.
//
// Usage: ./sched_experiment <output.csv>
#include "scheduler.h"

#include <cstdlib>
#include <fstream>
#include <iostream>

using namespace std;

const int    ROUNDS = 50;
const double SECONDS_PER_PAGE = 1.0;

// Makes a list of waiting jobs with random page counts.
static vector<Job> makeJobs(int count)
{
    vector<Job> jobs;
    for (int i = 1; i <= count; i++) {
        Job job = {};
        job.id = i;
        job.priority = 2;
        job.state = JOB_QUEUED;
        job.totalPages = 1 + rand() % 20;
        jobs.push_back(job);
    }
    return jobs;
}

// Prints all jobs on one simulated printer, returns the average waiting time.
// "jobs" is a copy, so both algorithms start with the same list.
static double averageWait(vector<Job> jobs, int algorithm)
{
    double clock = 0;
    double totalWait = 0;
    int next = pickNextJob(jobs, algorithm);
    while (next >= 0) {
        totalWait += clock;                 // this job waited until now
        clock += jobs[next].totalPages * SECONDS_PER_PAGE;
        jobs[next].state = JOB_DONE;
        next = pickNextJob(jobs, algorithm);
    }
    return totalWait / jobs.size();
}

// Runs both algorithms for 5, 10, ... 50 jobs and writes the CSV file.
int main(int argc, char *argv[])
{
    if (argc != 2) {
        cerr << "Usage: " << argv[0] << " <output.csv>" << endl;
        return 1;
    }
    ofstream csv(argv[1]);
    if (!csv) {
        cerr << "Cannot write " << argv[1] << endl;
        return 1;
    }
    srand(325);                             // same jobs on every run
    csv << "jobs,fcfs_wait_s,sjf_wait_s" << endl;
    for (int count = 5; count <= 50; count += 5) {
        double fcfs = 0;
        double sjf = 0;
        for (int i = 0; i < ROUNDS; i++) {
            vector<Job> jobs = makeJobs(count);
            fcfs += averageWait(jobs, ALGO_FCFS);
            sjf += averageWait(jobs, ALGO_SJF);
        }
        csv << count << "," << fcfs / ROUNDS << "," << sjf / ROUNDS << endl;
        cout << count << " jobs: FCFS " << fcfs / ROUNDS << " s, SJF "
             << sjf / ROUNDS << " s" << endl;
    }
    return 0;
}
