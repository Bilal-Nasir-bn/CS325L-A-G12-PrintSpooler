// client_main.cpp - console client: submit, list and cancel print jobs.
//
// One command:  ./client submit [-p 1|2|3] [-c copies] file...
//               ./client list
//               ./client cancel <job id>
// Interactive:  ./client        (then type the same commands, "exit" to leave)
#include "file_info.h"
#include "job_client.h"

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <poll.h>
#include <sstream>
#include <unistd.h>

using namespace std;

const int ANSWER_TIMEOUT = 3000;        // wait at most 3 seconds for the spooler

// Prints the commands.
static void printHelp()
{
    cout << "Commands:" << endl
         << "  submit [-p priority 1-3] [-c copies] file..." << endl
         << "  list" << endl
         << "  cancel <job id>" << endl
         << "  exit" << endl;
}

// Submits the files and waits until every job has an ID or was rejected.
static int submitCommand(JobClient &client, const vector<string> &words)
{
    int priority = 2;
    int copies = 1;
    vector<string> files;
    for (int i = 1; i < (int)words.size(); i++) {
        if (words[i] == "-p" && i + 1 < (int)words.size())
            priority = atoi(words[++i].c_str());
        else if (words[i] == "-c" && i + 1 < (int)words.size())
            copies = atoi(words[++i].c_str());
        else
            files.push_back(words[i]);
    }
    if (files.empty() || priority < 1 || priority > 3 || copies < 1 || copies > 99) {
        printHelp();
        return 1;
    }
    if (!spoolerRunning()) {
        cerr << "The spooler is not running." << endl;
        return 1;
    }

    int firstNew = client.getHistory().size();
    client.submitFiles(files, copies, priority);
    while (client.sendFinishedCopies() && clientStopRequested == 0)
        usleep(10 * 1000);

    // All requests are sent. Wait until the listener has received the job IDs.
    vector<HistoryItem> history = client.getHistory();
    for (int waited = 0; waited < ANSWER_TIMEOUT && clientStopRequested == 0; waited += 10) {
        history = client.getHistory();
        bool open = false;
        for (int i = firstNew; i < (int)history.size(); i++) {
            if (history[i].state == JOB_SENT)
                open = true;
        }
        if (!open)
            break;
        usleep(10 * 1000);
    }
    if (clientStopRequested != 0) {
        cout << endl << "Interrupted, unsent jobs were dropped." << endl;
        return 1;
    }

    int result = 0;
    for (int i = firstNew; i < (int)history.size(); i++) {
        if (history[i].state == JOB_REJECTED) {
            cout << history[i].file << ": rejected, " << history[i].note << endl;
            result = 1;
        } else if (history[i].jobId == 0) {
            cout << history[i].file << ": no answer from the spooler" << endl;
            result = 1;
        } else {
            cout << history[i].file << ": job ID " << history[i].jobId << ", "
                 << history[i].pages << " page(s), " << history[i].type << endl;
        }
    }
    return result;
}

// Asks for the job list and prints it as a table.
static int listCommand(JobClient &client)
{
    ReplyMsg reply;
    while (client.getReply(reply)) {
        // throw away old messages
    }
    if (!client.requestList()) {
        cerr << "The spooler is not running." << endl;
        return 1;
    }
    for (int waited = 0; waited < ANSWER_TIMEOUT && clientStopRequested == 0; waited += 10) {
        while (client.getReply(reply)) {
            if (reply.type == REPLY_LIST_BEGIN)
                printf("%-5s %-12s %-24s %-8s %-8s %-10s\n",
                       "ID", "USER", "FILE", "PAGES", "PRIORITY", "STATE");
            if (reply.type == REPLY_LIST_JOB)
                printf("%-5d %-12s %-24.24s %-8s %-8d %-10s\n", reply.jobId,
                       reply.user, reply.title,
                       (to_string(reply.pagesDone) + "/" + to_string(reply.pages)).c_str(),
                       reply.priority, jobStateText(reply.state).c_str());
            if (reply.type == REPLY_LIST_END) {
                fflush(stdout);
                return 0;
            }
        }
        usleep(10 * 1000);
    }
    cerr << "No answer from the spooler." << endl;
    return 1;
}

// Cancels one job and prints the answer.
static int cancelCommand(JobClient &client, const vector<string> &words)
{
    if (words.size() != 2 || atoi(words[1].c_str()) < 1) {
        printHelp();
        return 1;
    }
    ReplyMsg reply;
    while (client.getReply(reply)) {
        // throw away old messages
    }
    int jobId = atoi(words[1].c_str());
    if (!client.cancelJob(jobId)) {
        cerr << "The spooler is not running." << endl;
        return 1;
    }
    for (int waited = 0; waited < ANSWER_TIMEOUT && clientStopRequested == 0; waited += 10) {
        while (client.getReply(reply)) {
            if (reply.jobId != jobId)
                continue;
            if (reply.type == REPLY_ERROR) {
                cout << "Not cancelled: " << reply.title << endl;
                return 1;
            }
            if (reply.type == REPLY_STATUS && reply.state == JOB_CANCELLED) {
                cout << "Job " << jobId << " cancelled." << endl;
                return 0;
            }
        }
        usleep(10 * 1000);
    }
    cerr << "No answer from the spooler." << endl;
    return 1;
}

// Runs one command that was split into words.
static int runCommand(JobClient &client, const vector<string> &words)
{
    if (words[0] == "submit")
        return submitCommand(client, words);
    if (words[0] == "list")
        return listCommand(client);
    if (words[0] == "cancel")
        return cancelCommand(client, words);
    printHelp();
    return 1;
}

// Reads one line from the keyboard. Returns false at end-of-file or on SIGINT.
// poll() waits for the keyboard and for the signal pipe at the same time.
static bool readLine(string &line)
{
    line = "";
    while (clientStopRequested == 0) {
        struct pollfd inputs[2] = { { STDIN_FILENO, POLLIN, 0 },
                                    { clientSignalPipe[0], POLLIN, 0 } };
        if (poll(inputs, 2, -1) < 0)
            continue;                       // interrupted by a signal
        if (inputs[1].revents != 0)
            return false;
        char letter;
        if (read(STDIN_FILENO, &letter, 1) != 1)
            return false;
        if (letter == '\n')
            return true;
        line += letter;
    }
    return false;
}

// Shows a prompt and runs commands until "exit", Ctrl+D or Ctrl+C.
static void interactiveConsole(JobClient &client)
{
    printHelp();
    string line;
    while (true) {
        cout << "spool> " << flush;
        if (!readLine(line))
            break;
        stringstream input(line);
        vector<string> words;
        string word;
        while (input >> word)
            words.push_back(word);
        if (words.empty())
            continue;
        if (words[0] == "exit")
            return;
        runCommand(client, words);
    }
    cout << endl;
}

// Starts the client, runs the command or the console, and cleans up.
int main(int argc, char *argv[])
{
    if (!installClientSignals()) {
        perror("signals");
        return 1;
    }
    JobClient client;
    bool interactive = (argc == 1);
    if (!client.start(interactive)) {
        perror("Cannot create the reply FIFO");
        return 1;
    }
    int result = 0;
    if (interactive)
        interactiveConsole(client);
    else
        result = runCommand(client, vector<string>(argv + 1, argv + argc));
    client.stop();
    return result;
}
