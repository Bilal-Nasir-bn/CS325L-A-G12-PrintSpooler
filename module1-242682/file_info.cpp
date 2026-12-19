// file_info.cpp - forks children that exec "wc -l" and "file" (M1, M2, M3).
#include "file_info.h"
#include "../app/protocol.h"

#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace std;

int clientSignalPipe[2] = { -1, -1 };
atomic<int> clientStopRequested(0);

// SIGINT / SIGTERM: remembers the request and wakes up the main thread.
static void onStopSignal(int)
{
    int savedErrno = errno;
    clientStopRequested = 1;
    char letter = 'S';
    ssize_t ignored = write(clientSignalPipe[1], &letter, 1);
    (void)ignored;
    errno = savedErrno;
}

// SIGCHLD: collects every finished child at once, so no zombie is left.
static void onChildSignal(int)
{
    int savedErrno = errno;
    while (waitpid(-1, NULL, WNOHANG) > 0) {
        // one more child was reaped
    }
    errno = savedErrno;
}

// Creates the signal pipe and installs both handlers.
bool installClientSignals()
{
    if (pipe2(clientSignalPipe, O_CLOEXEC) < 0)
        return false;
    struct sigaction action;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART;
    action.sa_handler = onStopSignal;
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGTERM, &action, NULL);

    action.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    action.sa_handler = onChildSignal;
    sigaction(SIGCHLD, &action, NULL);

    action.sa_handler = SIG_IGN;        // a dead spooler must not kill us
    sigaction(SIGPIPE, &action, NULL);
    return true;
}

// Runs "program option path" in a child and returns what it printed.
// The child sends its output through an unnamed pipe. It is reaped by the
// SIGCHLD handler above.
static string runProgram(const char *program, const char *option, const string &path)
{
    int outputPipe[2];
    if (pipe2(outputPipe, O_CLOEXEC) < 0)
        return "";

    pid_t child = fork();
    if (child < 0) {
        close(outputPipe[0]);
        close(outputPipe[1]);
        return "";
    }
    if (child == 0) {
        dup2(outputPipe[1], STDOUT_FILENO);
        char *arguments[] = { (char *)program, (char *)option, (char *)"--",
                              (char *)path.c_str(), NULL };
        execvp(program, arguments);
        _exit(127);                     // only reached if exec failed
    }

    close(outputPipe[1]);               // otherwise we never see end-of-file
    string output;
    char buffer[256];
    ssize_t n = read(outputPipe[0], buffer, sizeof(buffer));
    while (n > 0 || (n < 0 && errno == EINTR)) {
        if (n > 0)
            output.append(buffer, n);
        n = read(outputPipe[0], buffer, sizeof(buffer));
    }
    close(outputPipe[0]);
    return output;
}

// Counts the lines with "wc -l" and turns them into pages. Returns -1 on error.
int countPages(const string &path)
{
    string output = runProgram("wc", "-l", path);
    if (output == "")
        return -1;
    long lines = atol(output.c_str());
    long pages = (lines + LINES_PER_PAGE - 1) / LINES_PER_PAGE;
    if (pages < 1)
        pages = 1;                      // an empty file prints one blank page
    return (int)pages;
}

// Asks "file -bL" what kind of file this is, for example "ASCII text".
// -b leaves out the file name, -L follows symbolic links.
string findFileType(const string &path)
{
    string output = runProgram("file", "-bL", path);
    size_t end = output.find('\n');
    if (end != string::npos)
        output = output.substr(0, end);
    return output;
}
