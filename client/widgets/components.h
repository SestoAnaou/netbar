#pragma once
#include <QtWidgets>
#include <QtCharts/QChartView>

namespace UiParts {
QIcon lineIcon(int index, QColor ink = QColor("#D1D4DF"));
QVBoxLayout *section(const QString &title, QWidget *parent);
QWidget *pageHeader(const QString &title, const QString &subtitle, QWidget *parent);
QVBoxLayout *pageLayout(QWidget *page);
QChartView *createChartView(QWidget *parent);
QFrame *chartCard(QChartView *view, QWidget *parent);
QFrame *separator(QWidget *parent);
QWidget *createEmptyState(const QString &image, const QString &title, const QString &subtitle, QWidget *parent);
}
