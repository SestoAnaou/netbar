#include "mainwindow.h"
#include <QDateTime>
#include <QPainter>
#include <QToolTip>
#include <QtCharts>
#include <algorithm>

namespace {
// 深色主题坐标轴：次要文字色标签、白 8% 网格线、白 12% 轴线。
void styleAxis(QAbstractAxis *axis) {
    axis->setLabelsColor(QColor(QStringLiteral("#94A3B8")));
    axis->setTitleBrush(QBrush(QColor(QStringLiteral("#94A3B8"))));
    axis->setGridLineColor(QColor(255, 255, 255, 20));
    axis->setMinorGridLineColor(QColor(255, 255, 255, 10));
    axis->setLinePenColor(QColor(255, 255, 255, 31));
    QFont labelsFont = axis->labelsFont();
    labelsFont.setPixelSize(11);
    axis->setLabelsFont(labelsFont);
}
}

void MainWindow::replaceChart(QChartView *view, QChart *chart) {
    QChart *old = view->chart();
    chart->setBackgroundBrush(Qt::transparent);
    chart->setBackgroundRoundness(0);
    chart->setPlotAreaBackgroundVisible(false);
    chart->setMargins(QMargins(8, 8, 8, 8));
    chart->setTitleBrush(QBrush(QColor(QStringLiteral("#F1F5F9"))));
    QFont titleFont = chart->titleFont();
    titleFont.setPixelSize(16);
    titleFont.setBold(true);
    chart->setTitleFont(titleFont);
    chart->legend()->setLabelColor(QColor(QStringLiteral("#94A3B8")));
    view->setBackgroundBrush(Qt::transparent);
    view->setChart(chart);
    if (old) old->deleteLater();
}

void MainWindow::updateLineChart(QChartView *view, const QJsonArray &daily, const QString &title) {
    // Qt 6 图表类位于全局命名空间。
    const bool hourly = view == m_dashboardTrendChart;
    QList<QJsonObject> rows;
    for (const auto &value : daily) rows.append(value.toObject());
    std::sort(rows.begin(), rows.end(), [](const QJsonObject &a, const QJsonObject &b) {
        if (a.contains("hour")) return a["hour"].toInt() < b["hour"].toInt();
        return a["day"].toString() < b["day"].toString();
    });

    auto *series = new QLineSeries;
    double maximum = 0.0;
    QDateTime first;
    QDateTime last;
    if (hourly) {
        first = QDate::currentDate().startOfDay();
        series->append(first.toMSecsSinceEpoch(), 0);
    }
    for (const QJsonObject &row : rows) {
        const QDateTime date = hourly
            ? qMin(first.addSecs((row["hour"].toInt()+1)*3600), QDateTime::currentDateTime())
            : QDateTime::fromString(row["day"].toString(), QStringLiteral("yyyy-MM-dd"));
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
    if (hourly) last = qMax(last, first.addSecs(3600));
    if (first == last) {
        series->setPointsVisible(true);
        first = first.addDays(-1);
        last = last.addDays(1);
    }

    // 紫色曲线 + 向下渐隐的渐变填充：QLineSeries 不支持填充，用 QAreaSeries 承载。
    auto *lower = new QLineSeries;
    lower->append(first.toMSecsSinceEpoch(), 0);
    lower->append(last.toMSecsSinceEpoch(), 0);
    auto *area = new QAreaSeries(series, lower);
    series->setParent(area);
    lower->setParent(area);
    area->setPointsVisible(rows.size() <= 1);
    QLinearGradient fill(0, 0, 0, 1);
    fill.setCoordinateMode(QGradient::ObjectBoundingMode);
    fill.setColorAt(0, QColor(157, 116, 255, 80));
    fill.setColorAt(1, QColor(157, 116, 255, 0));
    area->setBrush(fill);
    area->setPen(QPen(QColor(QStringLiteral("#AB8AFF")), 2.5));

    auto *chart = new QChart;
    chart->setTitle(title);
    chart->legend()->hide();
    chart->addSeries(area);
    connect(area, &QAreaSeries::hovered, area, [series,hourly](const QPointF &pos, bool hover) {
        if (!hover || !series->count()) { QToolTip::hideText(); return; }
        auto nearest = series->at(0);
        for (auto pt : series->points())
            if (qAbs(pt.x()-pos.x())<qAbs(nearest.x()-pos.x())) nearest = pt;
        QToolTip::showText(QCursor::pos(), QDateTime::fromMSecsSinceEpoch(nearest.x()).toString(hourly ? "HH:mm" : "yyyy-MM-dd")
            + QString("   ¥ %1").arg(nearest.y(),0,'f',2));
    });
    auto *axisX = new QDateTimeAxis;
    axisX->setFormat(hourly ? "HH:mm" : "MM-dd");
    axisX->setTickCount(hourly ? 5 : qBound(2, int(first.daysTo(last))+1, 6));
    axisX->setRange(first, last);
    axisX->setGridLineVisible(false);
    auto *axisY = new QValueAxis;
    axisY->setTickCount(4);
    axisY->setLabelFormat(QStringLiteral("%.2f"));
    axisY->setRange(0, qMax(1.0, maximum * 1.2));
    axisY->setMinorTickCount(1);
    styleAxis(axisX);
    styleAxis(axisY);
    chart->addAxis(axisX, Qt::AlignBottom);
    chart->addAxis(axisY, Qt::AlignLeft);
    area->attachAxis(axisX);
    area->attachAxis(axisY);
    chart->setAnimationDuration(210);
    chart->setAnimationOptions(QChart::SeriesAnimations);
    replaceChart(view, chart);
}

void MainWindow::updateMachineChart(QChartView *view, const QJsonArray &machines, const QString &title) {
    // Qt 6 图表类位于全局命名空间。
    auto *set = new QBarSet(QStringLiteral("收入（元）"));
    QLinearGradient barFill(0, 0, 0, 1);
    barFill.setCoordinateMode(QGradient::ObjectBoundingMode);
    barFill.setColorAt(0, QColor(QStringLiteral("#AB8AFF")));
    barFill.setColorAt(1, QColor(QStringLiteral("#6366F1")));
    set->setBrush(barFill);
    set->setBorderColor(Qt::transparent);
    QStringList categories;
    double maximum = 0.0;
    QList<QJsonValue> ranked;
    for (const auto &value : machines) ranked.append(value);
    std::sort(ranked.begin(), ranked.end(), [](const auto &a, const auto &b) {
        return a.toObject()["income"].toInteger() < b.toObject()["income"].toInteger();
    });
    for (const auto &value : ranked.sliced(qMax(0,int(ranked.size())-5))) {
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
    auto *series = new QHorizontalBarSeries;
    series->append(set);
    auto *chart = new QChart;
    chart->setTitle(title + " · 前五");
    chart->legend()->hide();
    chart->addSeries(series);
    auto *axisX = new QBarCategoryAxis;
    axisX->append(categories);
    auto *axisY = new QValueAxis;
    axisY->setLabelFormat(QStringLiteral("%.2f"));
    axisY->setRange(0, qMax(1.0, maximum * 1.2));
    styleAxis(axisX);
    styleAxis(axisY);
    chart->addAxis(axisX, Qt::AlignLeft);
    chart->addAxis(axisY, Qt::AlignBottom);
    series->attachAxis(axisX);
    series->attachAxis(axisY);
    chart->setAnimationDuration(210);
    chart->setAnimationOptions(QChart::SeriesAnimations);
    replaceChart(view, chart);
}

void MainWindow::updatePaymentChart(QChartView *view, const QJsonArray &payments, const QString &title) {
    // Qt 6 图表类位于全局命名空间。
    auto *series = new QPieSeries;
    series->setHoleSize(0.62);
    series->setPieSize(0.94);
    if (payments.isEmpty()) {
        QPieSlice *slice = series->append(QStringLiteral("暂无数据"), 1);
        slice->setColor(QColor(255, 255, 255, 20));
        slice->setLabelColor(QColor(QStringLiteral("#94A3B8")));
        slice->setLabelVisible(true);
    } else {

        for (const auto &value : payments) {
            const QJsonObject row = value.toObject();
            const QString method = row["method"].toString();
            const QString name = method == QStringLiteral("balance") ? QStringLiteral("会员余额")
                : method == QStringLiteral("cash") ? QStringLiteral("现金") : QStringLiteral("扫码");
            const double income = row["income"].toInteger() / 100.0;
            QPieSlice *slice = series->append(name, income);
            slice->setColor(QColor(method=="balance" ? "#AB8AFF" : method=="cash" ? "#55DDB8" : "#589CF8"));
            slice->setBorderColor(QColor(QStringLiteral("#111730")));
            slice->setBorderWidth(2);
            slice->setLabelColor(QColor(QStringLiteral("#CBD5E1")));
            slice->setLabelVisible(true);
        }
    }
    auto *chart = new QChart;
    chart->setTitle(title);
    chart->addSeries(series);
    chart->legend()->setVisible(!payments.isEmpty());
    chart->legend()->setAlignment(Qt::AlignRight);
    chart->legend()->setFont(QFont("PingFang SC",12));
    for (auto *slice : series->slices()) {
        slice->setLabelVisible(false);
        connect(slice, &QPieSlice::hovered, slice, [slice](bool hover) {
            if (hover) QToolTip::showText(QCursor::pos(),QString("%1   ¥ %2   %3%").arg(slice->label()).arg(slice->value(),0,'f',2).arg(slice->percentage()*100,0,'f',1));
            else QToolTip::hideText();
        });
    }
    chart->setAnimationDuration(210);
    chart->setAnimationOptions(QChart::SeriesAnimations);
    replaceChart(view, chart);
}