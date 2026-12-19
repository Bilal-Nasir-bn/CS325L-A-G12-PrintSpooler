// shm_benchmark.cpp - compares shared memory with a FIFO (extra feature).
//
// A parent process sends messages of different sizes to a child process.
// Delivery time = from just before sending until the child has its own copy.
// CLOCK_MONOTONIC is the same clock in both processes, so the child can note
// the arrival time and send it back through a pipe.
//
// Usage: ./shm_benchmark <output.csv>
#include "../app/protocol.h"

#include <algorithm>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <sched.h>
#include <semaphore.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

using namespace std;

const char BENCH_FIFO[] = "/tmp/spool_bench_fifo";
const char BENCH_SHM[]  = "/print_spooler_bench";
const char BENCH_SEM[]  = "/print_spooler_bench_sem";
const int  ROUNDS  = 1000;
const int  MAX_SIZE = 1048576;

// Returns the time in microseconds.
static double microseconds()
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e6 + t.tv_nsec / 1e3;
}

// Returns the middle value, which ignores rare slow rounds.
static double median(vector<double> values)
{
    sort(values.begin(), values.end());
    return values[values.size() / 2];
}

// Lets this process and its later children run on CPU 0 only. Otherwise waking
// up a sleeping CPU takes longer than the delivery and hides the difference.
static void useOneCpu()
{
    cpu_set_t cpus;
    CPU_ZERO(&cpus);
    CPU_SET(0, &cpus);
    sched_setaffinity(0, sizeof(cpus), &cpus);
}

// Measures the FIFO: the kernel copies the data in and out again.
static double measureFifo(int size, const char *message)
{
    if (!createFifo(BENCH_FIFO))
        return -1;
    int back[2];
    if (pipe(back) < 0)
        return -1;

    pid_t child = fork();
    if (child == 0) {
        vector<char> buffer(size);
        int in = open(BENCH_FIFO, O_RDONLY);
        for (int i = 0; i < ROUNDS; i++) {
            readFull(in, buffer.data(), size);
            double arrived = microseconds();
            writeFull(back[1], &arrived, sizeof(arrived));
        }
        _exit(0);
    }

    vector<double> times;
    int out = open(BENCH_FIFO, O_WRONLY);
    for (int i = 0; i < ROUNDS; i++) {
        double start = microseconds();
        writeFull(out, message, size);
        double arrived = 0;
        readFull(back[0], &arrived, sizeof(arrived));
        times.push_back(arrived - start);
    }
    waitpid(child, NULL, 0);
    close(out);
    close(back[0]);
    close(back[1]);
    unlink(BENCH_FIFO);
    return median(times);
}

// Measures shared memory: one copy in, one copy out, and a named semaphore
// that tells the child that the message is ready.
static double measureSharedMemory(int size, const char *message)
{
    shm_unlink(BENCH_SHM);
    sem_unlink(BENCH_SEM);
    int fd = shm_open(BENCH_SHM, O_CREAT | O_RDWR, 0600);
    if (fd < 0 || ftruncate(fd, size) < 0)
        return -1;
    char *shared = (char *)mmap(NULL, size, PROT_READ | PROT_WRITE,
                                MAP_SHARED, fd, 0);
    close(fd);
    if (shared == MAP_FAILED)
        return -1;
    sem_t *ready = sem_open(BENCH_SEM, O_CREAT, 0600, 0);
    if (ready == SEM_FAILED)
        return -1;
    int back[2];
    if (pipe(back) < 0)
        return -1;

    pid_t child = fork();
    if (child == 0) {
        vector<char> buffer(size);
        for (int i = 0; i < ROUNDS; i++) {
            sem_wait(ready);
            memcpy(buffer.data(), shared, size);
            double arrived = microseconds();
            writeFull(back[1], &arrived, sizeof(arrived));
        }
        _exit(0);
    }

    vector<double> times;
    for (int i = 0; i < ROUNDS; i++) {
        double start = microseconds();
        memcpy(shared, message, size);
        sem_post(ready);
        double arrived = 0;
        readFull(back[0], &arrived, sizeof(arrived));
        times.push_back(arrived - start);
    }
    waitpid(child, NULL, 0);
    close(back[0]);
    close(back[1]);
    munmap(shared, size);
    sem_close(ready);
    shm_unlink(BENCH_SHM);
    sem_unlink(BENCH_SEM);
    return median(times);
}

// Runs both methods for every message size and writes the CSV file.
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

    useOneCpu();
    vector<char> message(MAX_SIZE, 'x');
    csv << "size_bytes,shared_memory_us,fifo_us" << endl;
    for (int size = 64; size <= MAX_SIZE; size *= 4) {
        double sharedTime = measureSharedMemory(size, message.data());
        double fifoTime = measureFifo(size, message.data());
        if (sharedTime < 0 || fifoTime < 0) {
            cerr << "Benchmark failed" << endl;
            return 1;
        }
        csv << size << "," << sharedTime << "," << fifoTime << endl;
        cout << size << " bytes: shared memory " << sharedTime
             << " us, FIFO " << fifoTime << " us" << endl;
    }
    return 0;
}
