// main_window.h - the shared window with the tabs of all modules.
#ifndef MAIN_WINDOW_H
#define MAIN_WINDOW_H

#include "../extra-feature/stats_tab.h"
#include "../module1-242682/job_client.h"
#include "../module1-242682/submit_tab.h"
#include "../module2-242829/queue_tab.h"
#include "../module3-242766/printers_tab.h"

#include <QCloseEvent>
#include <QLabel>
#include <QMainWindow>
#include <QSocketNotifier>
#include <QTabWidget>
#include <QTimer>
#include <string>
#include <vector>

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow(const vector<string> &spoolerArguments);
    bool startModules();            // starts the spooler and the client

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void askForList();
    void readReplies();
    void signalReceived();

private:
    void startSpooler();
    void stopModules();
    void showList();
    void showSpoolerState(bool running);

    JobClient    client;
    vector<string> spoolerArguments;
    pid_t        spoolerPid;        // 0 = we did not start a spooler
    bool         stopped;
    int          missedAnswers;

    ReplyMsg         listInfo;      // the list that is being received
    vector<ReplyMsg> listJobs;
    vector<ReplyMsg> listPrinters;

    SubmitTab   *submitTab;
    QueueTab    *queueTab;
    PrintersTab *printersTab;
    StatsTab    *statsTab;
    QLabel      *statusLabel;
    QTimer      *listTimer;
    QTimer      *replyTimer;
};

#endif
