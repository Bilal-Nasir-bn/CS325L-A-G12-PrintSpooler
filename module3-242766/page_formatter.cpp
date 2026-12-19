// page_formatter.cpp - forks a child that execs "fold -w 80" (M1 and M2).
#include "page_formatter.h"
#include "../app/protocol.h"

#include <cerrno>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace std;

// Runs "fold -w 80 file" and returns everything it printed.
static string runFold(const string &path)
{
    int pagePipe[2];
    if (pipe2(pagePipe, O_CLOEXEC) < 0)
        return "";

    pid_t child = fork();
    if (child < 0) {
        close(pagePipe[0]);
        close(pagePipe[1]);
        return "";
    }
    if (child == 0) {
        dup2(pagePipe[1], STDOUT_FILENO);   // fold writes into the pipe
        char *arguments[] = { (char *)"fold", (char *)"-w", (char *)"80",
                              (char *)path.c_str(), NULL };
        execvp("fold", arguments);
        _exit(127);
    }

    close(pagePipe[1]);                     // otherwise we never see the end
    string text;
    char buffer[4096];
    ssize_t n = read(pagePipe[0], buffer, sizeof(buffer));
    while (n > 0 || (n < 0 && errno == EINTR)) {
        if (n > 0)
            text.append(buffer, n);
        n = read(pagePipe[0], buffer, sizeof(buffer));
    }
    close(pagePipe[0]);
    while (waitpid(child, NULL, 0) < 0 && errno == EINTR) {
        // interrupted by a signal, wait again
    }
    return text;
}

// Splits the folded text into pages of LINES_PER_PAGE lines.
// An empty file still gives one (blank) page.
vector<string> formatPages(const string &path)
{
    string text = runFold(path);
    vector<string> pages;
    string page;
    int lines = 0;
    for (size_t i = 0; i < text.size(); i++) {
        page += text[i];
        if (text[i] == '\n')
            lines++;
        if (lines == LINES_PER_PAGE) {
            pages.push_back(page);
            page = "";
            lines = 0;
        }
    }
    if (page != "" || pages.empty())
        pages.push_back(page);
    return pages;
}
