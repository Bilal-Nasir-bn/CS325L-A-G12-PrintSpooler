// submit_tab.cpp - Submit tab (Module 1, M7).
//
// The tab never waits: submitFiles() only starts threads, and refresh() copies
// the job history that the listener thread keeps up to date.
#include "submit_tab.h"
#include "../app/theme.h"

#include <QFileDialog>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QVBoxLayout>

using namespace std;

// Builds the widgets of the tab.
SubmitTab::SubmitTab(JobClient *client)
{
    this->client = client;
    spoolerIsRunning = false;

    QGroupBox *newBox = new QGroupBox("New print job");
    fileList = new QListWidget();
    fileList->setMaximumHeight(130);
    QPushButton *addButton = new QPushButton("Add files...");
    removeButton = new QPushButton("Remove");

    QVBoxLayout *fileButtons = new QVBoxLayout();
    fileButtons->addWidget(addButton);
    fileButtons->addWidget(removeButton);
    fileButtons->addStretch();
    QHBoxLayout *fileRow = new QHBoxLayout();
    fileRow->addWidget(fileList, 1);
    fileRow->addLayout(fileButtons);

    priorityBox = new QComboBox();
    priorityBox->addItem("Low", 1);
    priorityBox->addItem("Normal", 2);
    priorityBox->addItem("High", 3);
    priorityBox->setCurrentIndex(1);
    copiesBox = new QSpinBox();
    copiesBox->setRange(1, 99);
    submitButton = new QPushButton("Submit");
    submitButton->setObjectName("primary");

    QHBoxLayout *optionRow = new QHBoxLayout();
    optionRow->addWidget(new QLabel("Priority:"));
    optionRow->addWidget(priorityBox);
    optionRow->addSpacing(16);
    optionRow->addWidget(new QLabel("Copies:"));
    optionRow->addWidget(copiesBox);
    optionRow->addStretch();
    optionRow->addWidget(submitButton);

    QVBoxLayout *newLayout = new QVBoxLayout(newBox);
    newLayout->addLayout(fileRow);
    newLayout->addLayout(optionRow);

    QGroupBox *jobsBox = new QGroupBox("My jobs");
    jobTable = createTable({ "Job ID", "File", "Type", "Pages", "Copies",
                             "Priority", "Status" });
    jobTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    jobTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    jobTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    jobTable->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    messageLabel = new QLabel();
    messageLabel->setObjectName("small");
    cancelButton = new QPushButton("Cancel selected job");
    QHBoxLayout *cancelRow = new QHBoxLayout();
    cancelRow->addWidget(messageLabel, 1);
    cancelRow->addWidget(cancelButton);
    QVBoxLayout *jobsLayout = new QVBoxLayout(jobsBox);
    jobsLayout->addWidget(jobTable);
    jobsLayout->addLayout(cancelRow);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->addWidget(newBox);
    layout->addWidget(jobsBox, 1);

    connect(addButton, &QPushButton::clicked, this, &SubmitTab::addFiles);
    connect(removeButton, &QPushButton::clicked, this, &SubmitTab::removeFile);
    connect(submitButton, &QPushButton::clicked, this, &SubmitTab::submitJobs);
    connect(cancelButton, &QPushButton::clicked, this, &SubmitTab::cancelJob);
    connect(fileList, &QListWidget::itemSelectionChanged, this, &SubmitTab::updateButtons);
    connect(jobTable, &QTableWidget::itemSelectionChanged, this, &SubmitTab::updateButtons);
    updateButtons();
}

// Opens the file picker and adds the chosen files to the list.
void SubmitTab::addFiles()
{
    QStringList files = QFileDialog::getOpenFileNames(this, "Choose text files");
    fileList->addItems(files);
    updateButtons();
}

// Removes the selected file from the list.
void SubmitTab::removeFile()
{
    delete fileList->currentItem();
    updateButtons();
}

// Hands all files to the client class; its threads do the work.
void SubmitTab::submitJobs()
{
    vector<string> files;
    for (int i = 0; i < fileList->count(); i++)
        files.push_back(fileList->item(i)->text().toLocal8Bit().toStdString());
    client->submitFiles(files, copiesBox->value(),
                        priorityBox->currentData().toInt());
    fileList->clear();
    showMessage("");
    refresh();
}

// Cancels the job in the selected row.
void SubmitTab::cancelJob()
{
    vector<HistoryItem> history = client->getHistory();
    int row = jobTable->currentRow();
    if (row >= 0 && row < (int)history.size())
        client->cancelJob(history[row].jobId);
}

// Enables only the buttons that make sense at this moment.
void SubmitTab::updateButtons()
{
    removeButton->setEnabled(fileList->currentItem() != NULL);
    submitButton->setEnabled(spoolerIsRunning && fileList->count() > 0);

    vector<HistoryItem> history = client->getHistory();
    int row = jobTable->currentRow();
    bool queued = row >= 0 && row < (int)history.size() &&
                  history[row].state == JOB_QUEUED;
    cancelButton->setEnabled(spoolerIsRunning && queued);
}

// Shows the newest state of all jobs of this window.
void SubmitTab::refresh()
{
    vector<HistoryItem> history = client->getHistory();
    bool newRows = (int)history.size() > jobTable->rowCount();
    jobTable->setRowCount(history.size());
    for (int i = 0; i < (int)history.size(); i++) {
        const HistoryItem &item = history[i];
        setCell(jobTable, i, 0, item.jobId > 0 ? QString::number(item.jobId) : "-");
        setCell(jobTable, i, 1, QString::fromLocal8Bit(item.file.c_str()));
        setCell(jobTable, i, 2, QString::fromStdString(item.type));
        setCell(jobTable, i, 3, item.pages > 0 ? QString::number(item.pages) : "-");
        setCell(jobTable, i, 4, QString::number(item.copies));
        setCell(jobTable, i, 5, priorityText(item.priority));
        setStateCell(jobTable, i, 6, QString::fromStdString(jobStateText(item.state)));
        if (item.note != "")
            jobTable->item(i, 6)->setToolTip(QString::fromStdString(item.note));
        if (item.state == JOB_REJECTED && newRows)
            showMessage("");
        if (item.state == JOB_REJECTED && i == (int)history.size() - 1)
            showMessage(QString::fromStdString(item.file + " was rejected: " + item.note));
    }
    if (newRows)
        jobTable->scrollToBottom();
    updateButtons();
}

// Remembers if jobs can be submitted at all.
void SubmitTab::setSpoolerRunning(bool running)
{
    spoolerIsRunning = running;
    updateButtons();
}

// Shows a short message below the job table.
void SubmitTab::showMessage(const QString &text)
{
    messageLabel->setText(text);
}
