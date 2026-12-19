// main_window.cpp - builds the window, starts the spooler, feeds the tabs.
//
// The window is also a client: every 500 ms it asks the spooler for the job and
// printer list through /tmp/spool_req. The listener thread receives the answer
// and puts it into a thread-safe queue, which readReplies() empties by timer.
// Nothing here ever waits, so the window cannot freeze.
#include "main_window.h"
#include "../module1-242682/file_info.h"

#include <QApplication>
#include <QStatusBar>
#include <cerrno>
#include <csignal>
#include <unistd.h>

using namespace std;

const int LIST_INTERVAL  = 500;         // milliseconds
const int REPLY_INTERVAL = 100;         // milliseconds
const int STOP_TIMEOUT   = 15000;       // milliseconds

// Builds the window with its four tabs.
MainWindow::MainWindow(const vector<string> &spoolerArguments)
{
    this->spoolerArguments = spoolerArguments;
    spoolerPid = 0;
    stopped = false;
    missedAnswers = 0;
    listInfo = {};

    submitTab = new SubmitTab(&client);
    queueTab = new QueueTab();
    printersTab = new PrintersTab();
    statsTab = new StatsTab();
    QTabWidget *tabs = new QTabWidget();
    tabs->addTab(submitTab, "Submit");
    tabs->addTab(queueTab, "Queue");
    tabs->addTab(printersTab, "Printers");
    tabs->addTab(statsTab, "Stats");
    setCentralWidget(tabs);
    setWindowTitle("Print Spooler Console");
    resize(960, 700);

    statusLabel = new QLabel("Starting...");
    statusBar()->addWidget(statusLabel);

    listTimer = new QTimer(this);
    replyTimer = new QTimer(this);
    connect(listTimer, &QTimer::timeout, this, &MainWindow::askForList);
    connect(replyTimer, &QTimer::timeout, this, &MainWindow::readReplies);

    // Self-pipe trick: the signal handler writes into this pipe and Qt calls
    // signalReceived() from its normal event loop.
    QSocketNotifier *notifier =
        new QSocketNotifier(clientSignalPipe[0], QSocketNotifier::Read, this);
    connect(notifier, &QSocketNotifier::activated, this, &MainWindow::signalReceived);
}

// Starts the client part, and a spooler if none is running yet.
bool MainWindow::startModules()
{
    if (!client.start(false))
        return false;
    if (!spoolerRunning())
        startSpooler();
    listTimer->start(LIST_INTERVAL);
    replyTimer->start(REPLY_INTERVAL);
    return true;
}

// Forks and execs ./spooler with the arguments of the window.
void MainWindow::startSpooler()
{
    string program = programFolder() + "/spooler";
    vector<char *> arguments;
    arguments.push_back((char *)"spooler");
    for (int i = 0; i < (int)spoolerArguments.size(); i++)
        arguments.push_back((char *)spoolerArguments[i].c_str());
    arguments.push_back(NULL);

    pid_t pid = fork();
    if (pid == 0) {
        execv(program.c_str(), arguments.data());
        _exit(127);
    }
    if (pid > 0)
        spoolerPid = pid;
}

// Timer: asks the spooler for a new list.
void MainWindow::askForList()
{
    missedAnswers++;                        // set back to 0 by showList()
    if (!client.requestList() || missedAnswers > 6)
        showSpoolerState(false);
}

// Timer: sends finished copies and handles all waiting answers.
void MainWindow::readReplies()
{
    client.sendFinishedCopies();
    ReplyMsg reply;
    while (client.getReply(reply)) {
        if (reply.type == REPLY_LIST_BEGIN) {
            listInfo = reply;
            listJobs.clear();
            listPrinters.clear();
        }
        if (reply.type == REPLY_LIST_JOB)
            listJobs.push_back(reply);
        if (reply.type == REPLY_LIST_PRINTER)
            listPrinters.push_back(reply);
        if (reply.type == REPLY_LIST_END)
            showList();
        if (reply.type == REPLY_ERROR && reply.jobId > 0)
            submitTab->showMessage(QString("Job %1: %2").arg(reply.jobId).arg(reply.title));
    }
    submitTab->refresh();
}

// Gives a complete list to the tabs.
void MainWindow::showList()
{
    missedAnswers = 0;
    queueTab->setJobs(listInfo, listJobs);
    printersTab->setPrinters(listPrinters);
    showSpoolerState(true);
}

// Updates the status bar and switches the buttons of the tabs on or off.
void MainWindow::showSpoolerState(bool running)
{
    submitTab->setSpoolerRunning(running);
    queueTab->setSpoolerRunning(running);
    printersTab->setSpoolerRunning(running);
    if (!running) {
        statusLabel->setText("Spooler is not running");
        statusLabel->setStyleSheet("color: #a11d1e; font-weight: bold;");
        return;
    }
    int waiting = 0;
    int problems = 0;
    for (int i = 0; i < (int)listJobs.size(); i++) {
        if (listJobs[i].state == JOB_QUEUED)
            waiting++;
    }
    for (int i = 0; i < (int)listPrinters.size(); i++) {
        if (listPrinters[i].state > PRINTER_PRINTING)
            problems++;
    }
    QString text = QString("Spooler running (pid %1)   |   %2   |   %3 job(s) waiting")
                   .arg(listInfo.pid)
                   .arg(listInfo.paused ? "queue paused" : "queue active")
                   .arg(waiting);
    if (problems > 0)
        text += QString("   |   %1 printer(s) need attention").arg(problems);
    statusLabel->setText(text);
    statusLabel->setStyleSheet("color: #191919;");
}

// SIGINT or SIGTERM arrived: close the window like the user would do.
void MainWindow::signalReceived()
{
    char letter;
    if (read(clientSignalPipe[0], &letter, 1) == 1)
        close();
}

// Closing the window shuts down all modules.
void MainWindow::closeEvent(QCloseEvent *event)
{
    hide();
    stopModules();
    event->accept();
    QApplication::quit();
}

// Stops the client and the spooler that we started, and waits for its end.
void MainWindow::stopModules()
{
    if (stopped)
        return;
    stopped = true;
    listTimer->stop();
    replyTimer->stop();
    client.stop();

    if (spoolerPid > 0) {
        kill(spoolerPid, SIGTERM);
        // The SIGCHLD handler reaps the spooler. After that, kill() with
        // signal 0 reports that the process does not exist any more.
        int waited = 0;
        while (kill(spoolerPid, 0) == 0 && waited < STOP_TIMEOUT) {
            usleep(20 * 1000);
            waited += 20;
        }
    }
    removeLeftovers();
}
