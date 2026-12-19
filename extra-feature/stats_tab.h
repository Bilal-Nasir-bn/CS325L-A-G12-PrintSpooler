// stats_tab.h - Stats tab of the Live Statistics Board (extra feature).
#ifndef STATS_TAB_H
#define STATS_TAB_H

#include "stats_board.h"

#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QTableWidget>
#include <QTimer>
#include <QWidget>

class StatsTab : public QWidget {
    Q_OBJECT
public:
    StatsTab();

private slots:
    void refresh();
    void rateChanged(int milliseconds);
    void resetClicked();

private:
    QWidget *createTile(const QString &name, QLabel *&number);

    QLabel       *queueNumber;
    QLabel       *startedNumber;
    QLabel       *averageNumber;
    QLabel       *lastNumber;
    QTableWidget *printerTable;
    QSlider      *rateSlider;
    QLabel       *rateLabel;
    QPushButton  *resetButton;
    QTimer       *timer;
};

#endif
