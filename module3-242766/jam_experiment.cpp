// jam_experiment.cpp - restart vs resume: jams per 100 pages vs completion time.
//
// It runs the real printer_worker with a 100-page job and a page time of 10 ms.
// Jams are placed evenly over the job and caused with the real signal SIGUSR2;
// an empty tray is refilled with SIGUSR1.
//
// Every measurement is repeated 3 times and the middle time is used.
//
// Usage: ./jam_experiment <output.csv>      (the spooler must not be running)
#include "../app/protocol.h"

#include <algorithm>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

using namespace std;

const int PAGES = 100;
const int ROUNDS = 3;
const char TEXT_FILE[] = "/tmp/spool_jam_experiment.txt";

// Starts a worker whose stdin is a pipe. Returns its pid, or -1.
static pid_t startWorker(const string &mode, int &jobFd)
{
    int jobPipe[2];
    if (pipe2(jobPipe, O_CLOEXEC) < 0)
        return -1;
    string program = programFolder() + "/printer_worker";
    pid_t pid = fork();
    if (pid == 0) {
        dup2(jobPipe[0], STDIN_FILENO);
        execl(program.c_str(), "printer_worker", "1", mode.c_str(), "10", (char *)NULL);
        _exit(127);
    }
    close(jobPipe[0]);
    jobFd = jobPipe[1];
    return pid;
}

// Prints the 100-page job with this many jams. Returns the time in seconds.
static double printOnce(const string &mode, int jams, int statusFd)
{
    int jobFd;
    pid_t worker = startWorker(mode, jobFd);
    if (worker < 0)
        return -1;

    JobMsg job = {};
    job.jobId = 999999;                     // does not touch output of real jobs
    job.pages = PAGES;
    job.copies = 1;
    copyText(job.path, sizeof(job.path), TEXT_FILE);
    double start = nowSeconds();
    writeFull(jobFd, &job, sizeof(job));

    int jamsDone = 0;
    StatusMsg status = {};
    while (status.type != STATUS_FINISHED &&
           readFull(statusFd, &status, sizeof(status))) {
        int nextJamPage = (jamsDone + 1) * PAGES / (jams + 1);
        if (status.type == STATUS_PAGE_DONE && jamsDone < jams &&
            status.page >= nextJamPage) {
            jamsDone++;
            kill(worker, SIGUSR2);          // jam on
        }
        if (status.type == STATUS_JAM)
            kill(worker, SIGUSR2);          // jam cleared at once
        if (status.type == STATUS_NO_PAPER)
            kill(worker, SIGUSR1);          // refill
    }
    double seconds = nowSeconds() - start;

    close(jobFd);                           // the worker reads EOF and exits
    waitpid(worker, NULL, 0);
    return seconds;
}

// Repeats the measurement and returns the middle time.
static double measure(const string &mode, int jams)
{
    vector<double> times;
    for (int i = 0; i < ROUNDS; i++) {
        // A new FIFO descriptor each time, so no old messages are left in it.
        int statusFd = open(STATUS_FIFO, O_RDWR | O_CLOEXEC);
        times.push_back(printOnce(mode, jams, statusFd));
        close(statusFd);
    }
    sort(times.begin(), times.end());
    return times[ROUNDS / 2];
}

// Runs both modes for 0, 2, ... 10 jams and writes the CSV file.
int main(int argc, char *argv[])
{
    if (argc != 2) {
        cerr << "Usage: " << argv[0] << " <output.csv>" << endl;
        return 1;
    }
    if (spoolerRunning()) {
        cerr << "Stop the spooler first, both use " << STATUS_FIFO << endl;
        return 1;
    }
    ofstream csv(argv[1]);
    ofstream text(TEXT_FILE);
    for (int i = 1; i <= PAGES * LINES_PER_PAGE; i++)
        text << "line " << i << "\n";
    text.close();
    if (!csv || !text || !createFolders() || !createFifo(STATUS_FIFO)) {
        cerr << "Cannot create the files for the experiment" << endl;
        return 1;
    }

    csv << "jams_per_100_pages,restart_s,resume_s" << endl;
    for (int jams = 0; jams <= 10; jams += 2) {
        double restart = measure("restart", jams);
        double resume = measure("resume", jams);
        csv << jams << "," << restart << "," << resume << endl;
        cout << jams << " jams: restart " << restart << " s, resume "
             << resume << " s" << endl;
    }
    unlink(STATUS_FIFO);
    unlink(TEXT_FILE);
    unlink((string(PRINTED_DIR) + "/job_999999.txt").c_str());
    return 0;
}
