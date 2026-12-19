// file_copy.cpp - spool copy with read/write or with mmap + memcpy (M6).
//
// Both functions stop early when clientStopRequested is set (SIGINT).
#include "file_copy.h"
#include "file_info.h"
#include "../app/protocol.h"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace std;

const size_t BUFFER_SIZE = 4096;            // 4 KB buffer for read/write
const size_t MMAP_STEP   = 1024 * 1024;     // memcpy 1 MB, then check for SIGINT

// Copies with a 4 KB buffer: one read() and one write() per 4 KB.
static bool copyWithReadWrite(int source, int target)
{
    char buffer[BUFFER_SIZE];
    while (clientStopRequested == 0) {
        ssize_t n = read(source, buffer, BUFFER_SIZE);
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
            return false;
        if (n == 0)
            return true;                    // end of file
        if (!writeFull(target, buffer, n))
            return false;
    }
    return false;                           // stopped by SIGINT
}

// Copies with mmap: both files become memory and memcpy() moves the data.
static bool copyWithMmap(int source, int target)
{
    struct stat info;
    if (fstat(source, &info) < 0)
        return false;
    size_t size = info.st_size;
    if (size == 0)
        return true;                        // mmap cannot map an empty file

    // posix_fallocate makes the target as big as the source and reserves the
    // disk space, so a full disk gives an error here and not a crash later.
    if (posix_fallocate(target, 0, size) != 0)
        return false;
    char *from = (char *)mmap(NULL, size, PROT_READ, MAP_PRIVATE, source, 0);
    if (from == MAP_FAILED)
        return false;
    char *to = (char *)mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, target, 0);
    if (to == MAP_FAILED) {
        munmap(from, size);
        return false;
    }
    size_t done = 0;
    while (done < size && clientStopRequested == 0) {
        size_t step = min(MMAP_STEP, size - done);
        memcpy(to + done, from + done, step);
        done += step;
    }
    munmap(from, size);
    munmap(to, size);
    return done == size;
}

// Copies a file with the chosen method. A half-written copy is deleted.
bool copyFile(const string &source, const string &target, int method)
{
    int from = open(source.c_str(), O_RDONLY | O_CLOEXEC);
    if (from < 0)
        return false;
    int to = open(target.c_str(), O_CREAT | O_TRUNC | O_RDWR | O_CLOEXEC, 0600);
    if (to < 0) {
        close(from);
        return false;
    }
    bool ok;
    if (method == COPY_MMAP)
        ok = copyWithMmap(from, to);
    else
        ok = copyWithReadWrite(from, to);
    close(from);
    close(to);
    if (!ok)
        unlink(target.c_str());
    return ok;
}
