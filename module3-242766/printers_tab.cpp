// printers_tab.cpp - Printers tab (Module 3, M7).
#include "printers_tab.h"
#include "../app/theme.h"

#include <QHBoxLayout>
#include <QScrollArea>
#include <QVBoxLayout>
#include <csignal>

using namespace std;

const int CARDS_PER_ROW = 2;

// Builds the card of one printer.
PrinterCard::PrinterCard(int printerId)
{
    workerPid = -1;
    setObjectName("card");

    QLabel *nameLabel = new QLabel("Printer " + QString::number(printerId));
    nameLabel->setObjectName("title");
    stateLabel = new QLabel();
    stateLabel->setAlignment(Qt::AlignCenter);
    stateLabel->setMinimumWidth(110);
    QHBoxLayout *topRow = new QHBoxLayout();
    topRow->addWidget(nameLabel, 1);
    topRow->addWidget(stateLabel);

    jobLabel = new QLabel();
    pageBar = new QProgressBar();
    paperBar = new QProgressBar();
    paperBar->setRange(0, TRAY_SIZE);
    paperBar->setFormat("%v of %m sheets");
    QGridLayout *bars = new QGridLayout();
    bars->addWidget(new QLabel("Job"), 0, 0);
    bars->addWidget(pageBar, 0, 1);
    bars->addWidget(new QLabel("Paper"), 1, 0);
    bars->addWidget(paperBar, 1, 1);

    jamButton = new QPushButton("Paper jam");
    refillButton = new QPushButton("Refill paper");
    QHBoxLayout *buttons = new QHBoxLayout();
    buttons->addWidget(jamButton);
    buttons->addWidget(refillButton);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(10);
    layout->addLayout(topRow);
    layout->addWidget(jobLabel);
    layout->addLayout(bars);
    layout->addLayout(buttons);

    connect(jamButton, &QPushButton::clicked, this, &PrinterCard::jamClicked);
    connect(refillButton, &QPushButton::clicked, this, &PrinterCard::refillClicked);
}

// Sends SIGUSR2 to the worker: paper jam on or off.
void PrinterCard::jamClicked()
{
    if (workerPid > 0)
        kill(workerPid, SIGUSR2);
}

// Sends SIGUSR1 to the worker: refill the paper tray.
void PrinterCard::refillClicked()
{
    if (workerPid > 0)
        kill(workerPid, SIGUSR1);
}

// Shows the newest state of this printer.
void PrinterCard::setPrinter(const ReplyMsg &printer)
{
    workerPid = printer.pid;
    QString state = QString::fromStdString(printerStateText(printer.state));
    stateLabel->setText(state);
    stateLabel->setStyleSheet(
        QString("background: %1; color: %2; font-weight: bold;"
                "border-radius: 4px; padding: 4px 10px;")
        .arg(stateBackColor(state).name()).arg(stateTextColor(state).name()));

    if (printer.jobId > 0) {
        jobLabel->setText(QString("Job %1: %2").arg(printer.jobId)
                          .arg(QString::fromLocal8Bit(printer.title)));
        pageBar->setRange(0, max(1, printer.pages));
        pageBar->setValue(printer.pagesDone);
        pageBar->setFormat("page %v of %m");
    } else {
        jobLabel->setText("No job");
        pageBar->setRange(0, 1);
        pageBar->setValue(0);
        pageBar->setFormat("");
    }
    paperBar->setValue(min(printer.paper, TRAY_SIZE));
    jamButton->setText(printer.state == PRINTER_JAMMED ? "Clear jam" : "Paper jam");
}

// Switches both buttons on or off.
void PrinterCard::setButtonsEnabled(bool enabled)
{
    jamButton->setEnabled(enabled);
    refillButton->setEnabled(enabled);
}

// Builds an empty tab; the cards appear with the first list.
PrintersTab::PrintersTab()
{
    QWidget *content = new QWidget();
    grid = new QGridLayout();
    grid->setSpacing(12);
    QVBoxLayout *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(12, 12, 12, 12);
    contentLayout->addLayout(grid);
    contentLayout->addStretch();

    QScrollArea *scroll = new QScrollArea();    // needed for many printers
    scroll->setWidget(content);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(scroll);
}

// Creates or removes cards when needed and updates all of them.
void PrintersTab::setPrinters(const vector<ReplyMsg> &printers)
{
    while (cards.size() > printers.size()) {
        delete cards.back();
        cards.pop_back();
    }
    while (cards.size() < printers.size()) {
        int index = cards.size();
        PrinterCard *card = new PrinterCard(index + 1);
        grid->addWidget(card, index / CARDS_PER_ROW, index % CARDS_PER_ROW);
        cards.push_back(card);
    }
    for (int i = 0; i < (int)cards.size(); i++)
        cards[i]->setPrinter(printers[i]);
}

// Switches the buttons off while there is no spooler.
void PrintersTab::setSpoolerRunning(bool running)
{
    if (!running)
        setPrinters(vector<ReplyMsg>());        // the workers are gone, too
    for (int i = 0; i < (int)cards.size(); i++)
        cards[i]->setButtonsEnabled(running);
}
