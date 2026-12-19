// theme.h - colors, fonts and table helpers used by all tabs.
#ifndef THEME_H
#define THEME_H

#include <QApplication>
#include <QColor>
#include <QString>
#include <QTableWidget>

void   applyTheme(QApplication &app);
QColor stateTextColor(const QString &state);
QColor stateBackColor(const QString &state);
QString priorityText(int priority);

QTableWidget *createTable(const QStringList &headers);
void setCell(QTableWidget *table, int row, int column, const QString &text);
void setStateCell(QTableWidget *table, int row, int column, const QString &state);

#endif
