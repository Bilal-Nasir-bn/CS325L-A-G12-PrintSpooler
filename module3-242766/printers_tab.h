// printers_tab.h - Printers tab: one card per printer (M7).
#ifndef PRINTERS_TAB_H
#define PRINTERS_TAB_H

#include "../app/protocol.h"

#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QWidget>
#include <vector>

// Card of one printer: state, progress bar, jam and refill buttons.
class PrinterCard : public QFrame {
    Q_OBJECT
public:
    PrinterCard(int printerId);
    void setPrinter(const ReplyMsg &printer);
    void setButtonsEnabled(bool enabled);

private slots:
    void jamClicked();
    void refillClicked();

private:
    int           workerPid;
    QLabel       *stateLabel;
    QLabel       *jobLabel;
    QProgressBar *pageBar;
    QProgressBar *paperBar;
    QPushButton  *jamButton;
    QPushButton  *refillButton;
};

class PrintersTab : public QWidget {
    Q_OBJECT
public:
    PrintersTab();
    // Called by the window with the newest list from the spooler.
    void setPrinters(const vector<ReplyMsg> &printers);
    void setSpoolerRunning(bool running);

private:
    QGridLayout          *grid;
    vector<PrinterCard *> cards;
};

#endif
