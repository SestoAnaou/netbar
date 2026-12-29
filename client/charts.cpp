#include "mainwindow.h"
#include <QDateTime>
#include <QPainter>
#include <QtCharts>
#include <algorithm>

void MainWindow::replaceChart(QChartView *view, QChart *chart) {
    QChart *old = view->chart();
    chart->setBackgroundBrush(QBrush(Qt::white));
    chart->setBackgroundRoundness(12);
    chart->setMargins(QMargins(12, 12, 12, 12));
    chart->setTitleFont(QFont(QString(), 12, QFont::Bold));
    view->setChart(chart);
    if (old) old->deleteLater();
}

void MainWindow::updateLineChart(QChartView *view, const QJsonArray &daily, const QString &title) {
    // Qt 6 图表类位于全局命名空间。
    QList<QJsonObject> rows;
    for (const auto &value : daily) rows.append(value.toObject());
    std::sort(rows.begin(), rows.end(), [](const QJsonObject &a, const QJsonObject &b) {
        return a["day"].toString() < b["day"].toString();
    });

    auto *series = new QLineSeries;
    series->setColor(QColor(QStringLiteral("#356BFF")));
    QPen pen(QColor(QStringLiteral("#356BFF")));
    pen.setWidth(3);
    series->setPen(pen);
    double maximum = 0.0;
    QDateTime first;
    QDateTime last;
    for (const QJsonObject &row : rows) {
        const QDateTime date = QDateTime::fromString(row["day"].toString(), QStringLiteral("yyyy-MM-dd"));
        const double income = row["income"].toInteger() / 100.0;
        if (!date.isValid()) continue;
        series->append(date.toMSecsSinceEpoch(), income);
        maximum = qMax(maximum, income);
        if (!first.isValid() || date < first) first = date;
        if (!last.isValid() || date > last) last = date;
    }
    if (!first.isValid()) {
        first = QDateTime(QDate::currentDate().addDays(-6), QTime(0, 0));
        last = QDateTime(QDate::currentDate(), QTime(0, 0));
    }
    if (first == last) {
        first = first.addDays(-1);
        last = last.addDays(1);
    }

    auto *chart = new QChart;
    chart->setTitle(title);
    chart->legend()->hide();
    chart->addSeries(series);
    auto *axisX = new QDateTimeAxis;
    axisX->setFormat(QStringLiteral("MM-dd"));
    axisX->setTitleText(QStringLiteral("日期"));
    axisX->setRange(first, last);
    axisX->setLabelsAngle(-30);
    auto *axisY = new QValueAxis;
    axisY->setTitleText(QStringLiteral("收入（元）"));
    axisY->setLabelFormat(QStringLiteral("%.2f"));
    axisY->setRange(0, qMax(1.0, maximum * 1.2));
    axisY->setMinorTickCount(1);
    chart->addAxis(axisX, Qt::AlignBottom);
    chart->addAxis(axisY, Qt::AlignLeft);
    series->attachAxis(axisX);
    series->attachAxis(axisY);
    chart->setAnimationOptions(QChart::SeriesAnimations);
    replaceChart(view, chart);
}

void MainWindow::updateMachineChart(QChartView *view, const QJsonArray &machines, const QString &title) {
    // Qt 6 图表类位于全局命名空间。
    auto *set = new QBarSet(QStringLiteral("收入（元）"));
    set->setColor(QColor(QStringLiteral("#24A674")));
    QStringList categories;
    double maximum = 0.0;
    for (const auto &value : machines) {
        const QJsonObject row = value.toObject();
        const double income = row["income"].toInteger() / 100.0;
        *set << income;
        categories.append(QStringLiteral("%1号").arg(row["machine_id"].toInt()));
        maximum = qMax(maximum, income);
    }
    if (categories.isEmpty()) {
        *set << 0;
        categories.append(QStringLiteral("暂无数据"));
    }
    auto *series = new QBarSeries;
    series->append(set);
    auto *chart = new QChart;
    chart->setTitle(title);
    chart->legend()->hide();
    chart->addSeries(series);
    auto *axisX = new QBarCategoryAxis;
    axisX->append(categories);
    auto *axisY = new QValueAxis;
    axisY->setLabelFormat(QStringLiteral("%.2f"));
    axisY->setRange(0, qMax(1.0, maximum * 1.2));
    chart->addAxis(axisX, Qt::AlignBottom);
    chart->addAxis(axisY, Qt::AlignLeft);
    series->attachAxis(axisX);
    series->attachAxis(axisY);
    chart->setAnimationOptions(QChart::SeriesAnimations);
    replaceChart(view, chart);
}

void MainWindow::updatePaymentChart(QChartView *view, const QJsonArray &payments, const QString &title) {
    // Qt 6 图表类位于全局命名空间。
    auto *series = new QPieSeries;
    series->setHoleSize(0.42);
    if (payments.isEmpty()) {
        QPieSlice *slice = series->append(QStringLiteral("暂无数据"), 1);
        slice->setColor(QColor(QStringLiteral("#DCE3EC")));
        slice->setLabelVisible(true);
    } else {
        const QList<QColor> colors{QColor("#356BFF"), QColor("#24A674"), QColor("#E99A2D"), QColor("#8864D8")};
        int index = 0;
        for (const auto &value : payments) {
            const QJsonObject row = value.toObject();
            const QString method = row["method"].toString();
            const QString name = method == QStringLiteral("balance") ? QStringLiteral("会员余额")
                : method == QStringLiteral("cash") ? QStringLiteral("现金") : QStringLiteral("扫码");
            const double income = row["income"].toInteger() / 100.0;
            QPieSlice *slice = series->append(QStringLiteral("%1  %2元").arg(name).arg(income, 0, 'f', 2), income);
            slice->setColor(colors[index++ % colors.size()]);
            slice->setLabelVisible(true);
        }
    }
    auto *chart = new QChart;
    chart->setTitle(title);
    chart->addSeries(series);
    chart->legend()->setVisible(false);
    chart->setAnimationOptions(QChart::SeriesAnimations);
    replaceChart(view, chart);
}
