// queue_tab.h - Queue tab: all jobs, pause/resume, wait-time chart (M7).
#ifndef QUEUE_TAB_H
#define QUEUE_TAB_H

#include "../app/protocol.h"
#include "wait_chart.h"

#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QWidget>
#include <vector>

class QueueTab : public QWidget {
    Q_OBJECT
public:
    QueueTab();
    // Called by the window with the newest list from the spooler.
    void setJobs(const ReplyMsg &info, const vector<ReplyMsg> &jobs);
    void setSpoolerRunning(bool running);

private slots:
    void pauseClicked();

private:
    int           spoolerPid;
    QLabel       *stateLabel;
    QLabel       *detailLabel;
    QPushButton  *pauseButton;
    QTableWidget *jobTable;
    WaitChart    *chart;
};

#endif
