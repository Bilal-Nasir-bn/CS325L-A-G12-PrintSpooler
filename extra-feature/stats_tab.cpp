// stats_tab.cpp - shows the counters from shared memory.
#include "stats_tab.h"
#include "../app/theme.h"

#include <QGroupBox>
#include <QHBoxLayout>
#include <QVBoxLayout>

using namespace std;

const int START_RATE = 500;             // milliseconds between two refreshes

// Creates a white tile with a big number and its name.
QWidget *StatsTab::createTile(const QString &name, QLabel *&number)
{
    QFrame *tile = new QFrame();
    tile->setObjectName("card");
    number = new QLabel("-");
    number->setObjectName("number");
    QLabel *nameLabel = new QLabel(name);
    nameLabel->setObjectName("small");
    QVBoxLayout *layout = new QVBoxLayout(tile);
    layout->setContentsMargins(16, 12, 16, 12);
    layout->addWidget(number);
    layout->addWidget(nameLabel);
    return tile;
}

// Builds the widgets of the tab.
StatsTab::StatsTab()
{
    QHBoxLayout *tiles = new QHBoxLayout();
    tiles->setSpacing(12);
    tiles->addWidget(createTile("Jobs waiting", queueNumber));
    tiles->addWidget(createTile("Jobs started", startedNumber));
    tiles->addWidget(createTile("Average wait", averageNumber));
    tiles->addWidget(createTile("Last wait", lastNumber));

    QGroupBox *printerBox = new QGroupBox("Printers");
    printerTable = createTable({ "Printer", "Pages printed", "Paper jams",
                                 "Paper refills" });
    printerTable->setSelectionMode(QAbstractItemView::NoSelection);
    printerTable->setFocusPolicy(Qt::NoFocus);
    QVBoxLayout *printerLayout = new QVBoxLayout(printerBox);
    printerLayout->addWidget(printerTable);

    rateSlider = new QSlider(Qt::Horizontal);
    rateSlider->setRange(100, 2000);
    rateSlider->setSingleStep(100);
    rateSlider->setPageStep(100);
    rateSlider->setValue(START_RATE);
    rateLabel = new QLabel();
    rateLabel->setMinimumWidth(110);
    resetButton = new QPushButton("Reset counters");
    QHBoxLayout *controls = new QHBoxLayout();
    controls->addWidget(new QLabel("Refresh rate:"));
    controls->addWidget(rateSlider, 1);
    controls->addWidget(rateLabel);
    controls->addSpacing(16);
    controls->addWidget(resetButton);

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(12);
    layout->addLayout(tiles);
    layout->addWidget(printerBox, 1);
    layout->addLayout(controls);

    timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &StatsTab::refresh);
    connect(rateSlider, &QSlider::valueChanged, this, &StatsTab::rateChanged);
    connect(resetButton, &QPushButton::clicked, this, &StatsTab::resetClicked);
    timer->start(START_RATE);
    rateChanged(START_RATE);
}

// Reads the shared memory and shows the values. It attaches and detaches every
// time, so the tab keeps working when the spooler is restarted.
void StatsTab::refresh()
{
    StatsBoard board;
    StatsData data;
    bool available = board.attach() && board.readAll(data);
    resetButton->setEnabled(available);
    if (!available) {
        queueNumber->setText("-");
        startedNumber->setText("-");
        averageNumber->setText("-");
        lastNumber->setText("-");
        printerTable->setRowCount(0);
        return;
    }

    double average = data.jobsStarted > 0 ? data.totalWait / data.jobsStarted : 0;
    queueNumber->setText(QString::number(data.queueLength));
    startedNumber->setText(QString::number(data.jobsStarted));
    averageNumber->setText(QString::number(average, 'f', 1) + " s");
    lastNumber->setText(QString::number(data.lastWait, 'f', 1) + " s");
    printerTable->setRowCount(data.printerCount);
    for (int i = 0; i < data.printerCount; i++) {
        setCell(printerTable, i, 0, "Printer " + QString::number(i + 1));
        setCell(printerTable, i, 1, QString::number(data.printers[i].pagesPrinted));
        setCell(printerTable, i, 2, QString::number(data.printers[i].jams));
        setCell(printerTable, i, 3, QString::number(data.printers[i].refills));
    }
}

// The slider changes how often the shared memory is read.
void StatsTab::rateChanged(int milliseconds)
{
    timer->setInterval(milliseconds);
    rateLabel->setText(QString("every %1 ms").arg(milliseconds));
}

// Sets all counters in shared memory to zero.
void StatsTab::resetClicked()
{
    StatsBoard board;
    if (board.attach())
        board.resetCounters();
    refresh();
}
