// theme.cpp - one look for the whole window.
#include "theme.h"

#include <QHeaderView>
#include <QStyleFactory>

using namespace std;

// Sets the style, the light colors and the font size of the application.
void applyTheme(QApplication &app)
{
    app.setStyle(QStyleFactory::create("Fusion"));

    QPalette palette;                       // light, also on a dark desktop
    palette.setColor(QPalette::Window, QColor("#f4f5f7"));
    palette.setColor(QPalette::WindowText, QColor("#191919"));
    palette.setColor(QPalette::Base, QColor("#ffffff"));
    palette.setColor(QPalette::AlternateBase, QColor("#f8f9fa"));
    palette.setColor(QPalette::Text, QColor("#191919"));
    palette.setColor(QPalette::Button, QColor("#ffffff"));
    palette.setColor(QPalette::ButtonText, QColor("#191919"));
    palette.setColor(QPalette::ToolTipBase, QColor("#ffffff"));
    palette.setColor(QPalette::ToolTipText, QColor("#191919"));
    palette.setColor(QPalette::Highlight, QColor("#257de0"));
    palette.setColor(QPalette::HighlightedText, QColor("#ffffff"));
    app.setPalette(palette);

    QFont font = app.font();
    font.setPointSize(11);
    app.setFont(font);

    app.setStyleSheet(
        "QGroupBox { font-weight: bold; border: 1px solid #d5d8dc;"
        "  border-radius: 6px; margin-top: 12px; padding: 12px 8px 8px 8px;"
        "  background: #ffffff; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 4px; }"
        "QTabWidget::pane { border: 1px solid #d5d8dc; top: -1px; }"
        "QTabBar::tab { background: #e6e9ed; border: 1px solid #d5d8dc;"
        "  padding: 8px 24px; min-width: 70px; }"
        "QTabBar::tab:selected { background: #f4f5f7; border-bottom-color: #f4f5f7;"
        "  font-weight: bold; color: #1757ac; }"
        "QPushButton { background: #ffffff; border: 1px solid #b9bfc7;"
        "  border-radius: 4px; padding: 6px 16px; }"
        "QPushButton:hover { background: #eef4fc; border-color: #257de0; }"
        "QPushButton:pressed { background: #d9e8fa; }"
        "QPushButton:disabled { color: #9c9c9c; background: #f0f0f0; }"
        "QPushButton#primary { background: #1b64be; color: #ffffff;"
        "  border-color: #1757ac; font-weight: bold; }"
        "QPushButton#primary:hover { background: #2370cd; }"
        "QPushButton#primary:disabled { background: #b9c9dd; border-color: #b9c9dd; }"
        "QFrame#card { background: #ffffff; border: 1px solid #d5d8dc;"
        "  border-radius: 6px; }"
        "QLabel#title { font-size: 14pt; font-weight: bold; }"
        "QLabel#number { font-size: 20pt; font-weight: bold; }"
        "QLabel#small { color: #666666; }"
        "QHeaderView::section { background: #eef0f3; border: none;"
        "  border-bottom: 1px solid #d5d8dc; padding: 6px 3px; font-weight: bold; }"
        "QProgressBar { border: 1px solid #c2c7ce; border-radius: 4px;"
        "  text-align: center; background: #ffffff; min-height: 20px; }"
        "QProgressBar::chunk { background: #84b9f3; border-radius: 3px; }"
        "QStatusBar { background: #e6e9ed; }");
}

// Returns the text color of a job or printer state.
QColor stateTextColor(const QString &state)
{
    QString s = state.toLower();
    if (s == "printing")
        return QColor("#0f4a96");           // blue
    if (s == "done" || s == "idle")
        return QColor("#006c10");           // green
    if (s == "jammed" || s == "rejected" || s == "offline")
        return QColor("#a11d1e");           // red
    if (s == "no paper")
        return QColor("#8a4300");           // orange
    return QColor("#4a4a4a");               // gray: queued, copying, cancelled
}

// Returns the light background color of a job or printer state.
QColor stateBackColor(const QString &state)
{
    QString s = state.toLower();
    if (s == "printing")
        return QColor("#dcebfd");
    if (s == "done" || s == "idle")
        return QColor("#dff3e1");
    if (s == "jammed" || s == "rejected" || s == "offline")
        return QColor("#fbdfdf");
    if (s == "no paper")
        return QColor("#fde8d6");
    return QColor("#ebebeb");
}

// Returns the priority as a word.
QString priorityText(int priority)
{
    if (priority == 3)
        return "High";
    if (priority == 1)
        return "Low";
    return "Normal";
}

// Creates a read-only table with the same look on every tab.
QTableWidget *createTable(const QStringList &headers)
{
    QTableWidget *table = new QTableWidget(0, headers.size());
    table->setHorizontalHeaderLabels(headers);
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(30);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    return table;
}

// Writes a text into a table cell; the cell is created when it is missing.
void setCell(QTableWidget *table, int row, int column, const QString &text)
{
    QTableWidgetItem *item = table->item(row, column);
    if (item == NULL) {
        item = new QTableWidgetItem();
        table->setItem(row, column, item);
    }
    if (item->text() != text) {
        item->setText(text);
        item->setToolTip(text);
    }
}

// Writes a state into a table cell and colors it.
void setStateCell(QTableWidget *table, int row, int column, const QString &state)
{
    setCell(table, row, column, state);
    QTableWidgetItem *item = table->item(row, column);
    QFont font = table->font();
    font.setBold(true);
    item->setFont(font);
    item->setTextAlignment(Qt::AlignCenter);
    item->setForeground(stateTextColor(state));
    item->setBackground(stateBackColor(state));
}
