// wait_chart.cpp - draws the wait-time chart with QPainter.
#include "wait_chart.h"

#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

using namespace std;

const int GRID_LINES = 4;

// Prepares the widget; mouse tracking is needed for the tooltip.
WaitChart::WaitChart()
{
    setMinimumHeight(190);
    setMouseTracking(true);
}

// Stores new values and draws again.
void WaitChart::setBars(const vector<WaitBar> &bars)
{
    this->bars = bars;
    update();
}

// Returns the rectangle of the bars, without the space for the axis texts.
QRect WaitChart::plotArea() const
{
    return rect().adjusted(64, 22, -12, -44);
}

// Returns a round number above the highest bar: 1, 2, 4, 8, 20, 40, 80, ...
double WaitChart::axisMaximum() const
{
    double highest = 0;
    for (int i = 0; i < (int)bars.size(); i++)
        highest = max(highest, bars[i].seconds);
    double power = 1;
    while (power * 8 < highest)
        power *= 10;
    double maximum = power;
    while (maximum < highest)
        maximum *= 2;
    return maximum;
}

// Draws grid, axis texts and one bar per job.
void WaitChart::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), Qt::white);
    QRect area = plotArea();

    if (bars.empty()) {
        painter.setPen(QColor("#666666"));
        painter.drawText(rect(), Qt::AlignCenter, "No job has started printing yet");
        return;
    }

    double maximum = axisMaximum();
    for (int i = 0; i <= GRID_LINES; i++) {
        int y = area.bottom() - area.height() * i / GRID_LINES;
        painter.setPen(QColor(i == 0 ? "#c2c2c2" : "#e7e7e7"));
        painter.drawLine(area.left(), y, area.right(), y);
        painter.setPen(QColor("#666666"));
        painter.drawText(QRect(0, y - 10, area.left() - 8, 20),
                         Qt::AlignRight | Qt::AlignVCenter,
                         QString::number(maximum * i / GRID_LINES) + " s");
    }

    double slot = (double)area.width() / bars.size();
    double barWidth = min(24.0, slot * 0.6);
    int highest = 0;
    for (int i = 0; i < (int)bars.size(); i++) {
        if (bars[i].seconds > bars[highest].seconds)
            highest = i;
    }
    for (int i = 0; i < (int)bars.size(); i++) {
        double height = area.height() * bars[i].seconds / maximum;
        double x = area.left() + slot * i + (slot - barWidth) / 2;
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor("#257de0"));
        painter.drawRect(QRectF(x, area.bottom() - height, barWidth, height));

        painter.setPen(QColor("#666666"));
        painter.drawText(QRectF(area.left() + slot * i, area.bottom() + 4, slot, 18),
                         Qt::AlignCenter, "#" + QString::number(bars[i].jobId));
        if (i == highest) {                 // only the longest wait gets a number
            painter.setPen(QColor("#191919"));
            painter.drawText(QRectF(x - 30, area.bottom() - height - 20, barWidth + 60, 18),
                             Qt::AlignCenter,
                             QString::number(bars[i].seconds, 'f', 1) + " s");
        }
    }
    painter.setPen(QColor("#666666"));
    painter.drawText(QRect(area.left(), height() - 20, area.width(), 18),
                     Qt::AlignCenter, "Job ID (last started jobs)");
}

// Shows the exact waiting time of the bar under the mouse.
void WaitChart::mouseMoveEvent(QMouseEvent *event)
{
    QRect area = plotArea();
    if (bars.empty() || !area.contains(event->pos())) {
        QToolTip::hideText();
        return;
    }
    int index = (event->pos().x() - area.left()) * (int)bars.size() / area.width();
    index = min(index, (int)bars.size() - 1);
    QToolTip::showText(event->globalPos(),
                       "Job " + QString::number(bars[index].jobId) + " waited " +
                       QString::number(bars[index].seconds, 'f', 2) + " s", this);
}
