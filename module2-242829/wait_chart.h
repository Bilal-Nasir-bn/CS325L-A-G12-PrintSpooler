// wait_chart.h - bar chart with the waiting time of the last jobs (M7).
#ifndef WAIT_CHART_H
#define WAIT_CHART_H

#include <QWidget>
#include <vector>

using namespace std;

// One bar of the chart.
struct WaitBar {
    int    jobId;
    double seconds;
};

class WaitChart : public QWidget {
    Q_OBJECT
public:
    WaitChart();
    void setBars(const vector<WaitBar> &bars);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private:
    QRect plotArea() const;
    double axisMaximum() const;

    vector<WaitBar> bars;
};

#endif
