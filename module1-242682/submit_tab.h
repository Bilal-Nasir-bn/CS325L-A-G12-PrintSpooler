// submit_tab.h - Submit tab: choose files, set options, watch "my jobs" (M7).
#ifndef SUBMIT_TAB_H
#define SUBMIT_TAB_H

#include "job_client.h"

#include <QComboBox>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QWidget>

class SubmitTab : public QWidget {
    Q_OBJECT
public:
    SubmitTab(JobClient *client);
    void refresh();                 // called by the window's timer
    void setSpoolerRunning(bool running);
    void showMessage(const QString &text);

private slots:
    void addFiles();
    void removeFile();
    void submitJobs();
    void cancelJob();
    void updateButtons();

private:
    JobClient    *client;
    bool          spoolerIsRunning;
    QListWidget  *fileList;
    QComboBox    *priorityBox;
    QSpinBox     *copiesBox;
    QPushButton  *removeButton;
    QPushButton  *submitButton;
    QPushButton  *cancelButton;
    QTableWidget *jobTable;
    QLabel       *messageLabel;
};

#endif
