// queue_tab.cpp - Queue tab (Module 2, M7).
#include "queue_tab.h"
#include "../app/theme.h"

#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QVBoxLayout>
#include <csignal>

using namespace std;

const int CHART_JOBS = 12;              // the chart shows the last 12 jobs

// Builds the widgets of the tab.
QueueTab::QueueTab()
{
    spoolerPid = 0;
    stateLabel = new QLabel("Queue");
    stateLabel->setObjectName("title");
    detailLabel = new QLabel();
    detailLabel->setObjectName("small");
    pauseButton = new QPushButton("Pause queue");
    pauseButton->setObjectName("primary");

    QVBoxLayout *texts = new QVBoxLayout();
    texts->addWidget(stateLabel);
    texts->addWidget(detailLabel);
    QHBoxLayout *topRow = new QHBoxLayout();
    topRow->addLayout(texts, 1);
    topRow->addWidget(pauseButton);

    QGroupBox *jobsBox = new QGroupBox("Jobs");
    jobTable = createTable({ "ID", "User", "File", "Pages", "Priority",
                             "Printer", "State" });
    jobTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    QVBoxLayout *jobsLayout = new QVBoxLayout(jobsBox);
    jobsLayout->addWidget(jobTable);

    QGroupBox *chartBox = new QGroupBox("Waiting time per job (seconds)");
    chart = new WaitChart();
    QVBoxLayout *chartLayout = new QVBoxLayout(chartBox);
    chartLayout->addWidget(chart);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->addLayout(topRow);
    layout->addWidget(jobsBox, 1);
    layout->addWidget(chartBox);

    connect(pauseButton, &QPushButton::clicked, this, &QueueTab::pauseClicked);
}

// Sends SIGUSR1 to the spooler, which pauses or resumes the queue.
void QueueTab::pauseClicked()
{
    if (spoolerPid > 0)
        kill(spoolerPid, SIGUSR1);
}

// Shows the newest job list, the queue state and the chart.
void QueueTab::setJobs(const ReplyMsg &info, const vector<ReplyMsg> &jobs)
{
    spoolerPid = info.pid;

    int waiting = 0;
    vector<WaitBar> bars;
    bool newRows = (int)jobs.size() > jobTable->rowCount();
    jobTable->setRowCount(jobs.size());
    for (int i = 0; i < (int)jobs.size(); i++) {
        const ReplyMsg &job = jobs[i];
        if (job.state == JOB_QUEUED)
            waiting++;
        if (job.waitTime >= 0) {
            WaitBar bar = { job.jobId, job.waitTime };
            bars.push_back(bar);
        }
        setCell(jobTable, i, 0, QString::number(job.jobId));
        setCell(jobTable, i, 1, job.user);
        setCell(jobTable, i, 2, QString::fromLocal8Bit(job.title));
        setCell(jobTable, i, 3, QString("%1 / %2").arg(job.pagesDone).arg(job.pages));
        setCell(jobTable, i, 4, priorityText(job.priority));
        setCell(jobTable, i, 5, job.printerId > 0 ? QString::number(job.printerId) : "-");
        setStateCell(jobTable, i, 6, QString::fromStdString(jobStateText(job.state)));
    }
    if (newRows)
        jobTable->scrollToBottom();
    if ((int)bars.size() > CHART_JOBS)
        bars.erase(bars.begin(), bars.end() - CHART_JOBS);
    chart->setBars(bars);

    stateLabel->setText(info.paused ? "Queue is paused" : "Queue is running");
    pauseButton->setText(info.paused ? "Resume queue" : "Pause queue");
    detailLabel->setText(QString("%1 job(s) waiting, algorithm: %2")
                         .arg(waiting)
                         .arg(info.algorithm == ALGO_SJF ? "Shortest Job First (SJF)"
                                                         : "First Come First Served (FCFS)"));
}

// Switches the tab on or off when the spooler starts or stops.
void QueueTab::setSpoolerRunning(bool running)
{
    pauseButton->setEnabled(running);
    if (!running) {
        spoolerPid = 0;
        stateLabel->setText("Spooler is not running");
        detailLabel->setText("");
    }
}
