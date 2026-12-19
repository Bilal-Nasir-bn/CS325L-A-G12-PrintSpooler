// file_info.h - signals of the client, and child processes for "wc" and "file".
#ifndef FILE_INFO_H
#define FILE_INFO_H

#include <atomic>
#include <csignal>
#include <string>

using namespace std;

// The signal handler writes one byte here; poll() or Qt can wait for it.
extern int clientSignalPipe[2];
// Set to 1 by SIGINT / SIGTERM; copy threads check it and give up. It is
// atomic because a signal handler writes it while other threads read it.
extern atomic<int> clientStopRequested;

bool   installClientSignals();
int    countPages(const string &path);
string findFileType(const string &path);

#endif
