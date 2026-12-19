// copy_experiment.cpp - read/write vs mmap: file size vs copy time (M6).
//
// Every size is copied several times with each method and the middle time is
// used. The files are in the page cache, so this compares the copy methods and
// not the speed of the disk.
//
// Usage: ./copy_experiment <output.csv>
#include "file_copy.h"
#include "../app/protocol.h"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <unistd.h>
#include <vector>

using namespace std;

const int ROUNDS = 31;
const char SOURCE_FILE[] = "/var/tmp/spool_copy_source";
const char TARGET_FILE[] = "/var/tmp/spool_copy_target";

// Creates the source file with the given size.
static bool makeSource(int kilobytes)
{
    ofstream file(SOURCE_FILE, ios::binary);
    string block(1024, 'x');
    for (int i = 0; i < kilobytes; i++)
        file << block;
    file.close();
    return !file.fail();
}

// Copies the file ROUNDS times, returns the middle time in milliseconds.
static double measure(int method)
{
    vector<double> times;
    for (int i = 0; i < ROUNDS; i++) {
        unlink(TARGET_FILE);
        double start = nowSeconds();
        if (!copyFile(SOURCE_FILE, TARGET_FILE, method))
            return -1;
        times.push_back((nowSeconds() - start) * 1000);
    }
    sort(times.begin(), times.end());
    return times[ROUNDS / 2];
}

// Runs both methods from 4 KB to 64 MB and writes the CSV file.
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
    csv << "size_kb,read_write_ms,mmap_ms" << endl;
    for (int size = 4; size <= 65536; size *= 4) {
        if (!makeSource(size)) {
            cerr << "Cannot create the test file" << endl;
            return 1;
        }
        double readWrite = measure(COPY_READ_WRITE);
        double mapped = measure(COPY_MMAP);
        csv << size << "," << readWrite << "," << mapped << endl;
        cout << size << " KB: read/write " << readWrite << " ms, mmap "
             << mapped << " ms" << endl;
    }
    unlink(SOURCE_FILE);
    unlink(TARGET_FILE);
    return 0;
}
