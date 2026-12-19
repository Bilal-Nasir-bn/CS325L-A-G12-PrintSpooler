// protocol.cpp - small helper functions shared by all three modules.
#include "protocol.h"
#include "../extra-feature/stats_board.h"

#include <cerrno>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace std;

// Reads exactly "size" bytes. Returns false on end-of-file or error.
bool readFull(int fd, void *buffer, size_t size)
{
    char *position = (char *)buffer;
    size_t left = size;
    while (left > 0) {
        ssize_t n = read(fd, position, left);
        if (n < 0 && errno == EINTR)
            continue;               // a signal interrupted us, try again
        if (n <= 0)
            return false;
        position += n;
        left -= n;
    }
    return true;
}

// Writes exactly "size" bytes. Returns false on error.
bool writeFull(int fd, const void *buffer, size_t size)
{
    const char *position = (const char *)buffer;
    size_t left = size;
    while (left > 0) {
        ssize_t n = write(fd, position, left);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false;
        position += n;
        left -= n;
    }
    return true;
}

// Copies a string into a fixed-size char array and always ends it with '\0'.
void copyText(char *target, size_t size, const string &text)
{
    memset(target, 0, size);
    strncpy(target, text.c_str(), size - 1);
}

// Returns the current time in seconds (with fractions).
double nowSeconds()
{
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

// Creates a fresh FIFO; an old one with the same name is removed first.
bool createFifo(const char *path)
{
    unlink(path);
    return mkfifo(path, 0600) == 0;
}

// Creates the spool folder and the folder for printed pages.
bool createFolders()
{
    if (mkdir(SPOOL_DIR, 0755) < 0 && errno != EEXIST)
        return false;
    if (mkdir(PRINTED_DIR, 0755) < 0 && errno != EEXIST)
        return false;
    return true;
}

// Returns true if a spooler is reading the request FIFO right now.
// Opening a FIFO for writing with O_NONBLOCK fails when nobody reads it.
bool spoolerRunning()
{
    int fd = open(REQUEST_FIFO, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return false;
    close(fd);
    return true;
}

// Removes FIFOs and shared memory left behind by a spooler killed with -9.
void removeLeftovers()
{
    if (spoolerRunning())
        return;
    unlink(REQUEST_FIFO);
    unlink(STATUS_FIFO);
    StatsBoard::destroy();
}

// Returns the name of the reply FIFO that belongs to one client.
string replyFifoName(int pid)
{
    return REPLY_PREFIX + to_string(pid);
}

// Returns the folder of the running program, used to find the other programs.
string programFolder()
{
    char path[512];
    ssize_t n = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (n <= 0)
        return ".";
    path[n] = '\0';
    string full = path;
    return full.substr(0, full.rfind('/'));
}

// Returns the job state as a word for the user.
string jobStateText(int state)
{
    switch (state) {
    case JOB_COPYING:   return "copying";
    case JOB_SENT:      return "sent";
    case JOB_QUEUED:    return "queued";
    case JOB_PRINTING:  return "printing";
    case JOB_JAMMED:    return "jammed";
    case JOB_NO_PAPER:  return "no paper";
    case JOB_DONE:      return "done";
    case JOB_CANCELLED: return "cancelled";
    case JOB_REJECTED:  return "rejected";
    }
    return "unknown";
}

// Returns the printer state as a word for the user.
string printerStateText(int state)
{
    switch (state) {
    case PRINTER_IDLE:     return "idle";
    case PRINTER_PRINTING: return "printing";
    case PRINTER_JAMMED:   return "JAMMED";
    case PRINTER_NO_PAPER: return "no paper";
    case PRINTER_OFFLINE:  return "offline";
    }
    return "unknown";
}
