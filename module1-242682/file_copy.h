// file_copy.h - the two ways to copy a file into the spool folder (M6).
#ifndef FILE_COPY_H
#define FILE_COPY_H

#include <string>

using namespace std;

enum CopyMethod { COPY_READ_WRITE, COPY_MMAP };

bool copyFile(const string &source, const string &target, int method);

#endif
