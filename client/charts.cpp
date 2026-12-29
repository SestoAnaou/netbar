#include "mainwindow.h"
#include <QDateTime>
#include <QPainter>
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
    titleFont.setPixelSize(13);
    titleFont.setBold(true);
    chart->setTitleFont(titleFont);
    chart->legend()->setLabelColor(QColor(QStringLiteral("#94A3B8")));
    view->setBackgroundBrush(Qt::transparent);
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

    // 青色曲线 + 向下渐隐的渐变填充：QLineSeries 不支持填充，用 QAreaSeries 承载。
    auto *lower = new QLineSeries;
    lower->append(first.toMSecsSinceEpoch(), 0);
    lower->append(last.toMSecsSinceEpoch(), 0);
    auto *area = new QAreaSeries(series, lower);
    QLinearGradient fill(0, 0, 0, 1);
    fill.setCoordinateMode(QGradient::ObjectBoundingMode);
    fill.setColorAt(0, QColor(34, 211, 238, 80));
    fill.setColorAt(1, QColor(34, 211, 238, 0));
    area->setBrush(fill);
    area->setPen(QPen(QColor(QStringLiteral("#22D3EE")), 2.5));

    auto *chart = new QChart;
    chart->setTitle(title);
    chart->legend()->hide();
    chart->addSeries(area);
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
    styleAxis(axisX);
    styleAxis(axisY);
    chart->addAxis(axisX, Qt::AlignBottom);
    chart->addAxis(axisY, Qt::AlignLeft);
    area->attachAxis(axisX);
    area->attachAxis(axisY);
    chart->setAnimationOptions(QChart::SeriesAnimations);
    replaceChart(view, chart);
}

void MainWindow::updateMachineChart(QChartView *view, const QJsonArray &machines, const QString &title) {
    // Qt 6 图表类位于全局命名空间。
    auto *set = new QBarSet(QStringLiteral("收入（元）"));
    QLinearGradient barFill(0, 0, 0, 1);
    barFill.setCoordinateMode(QGradient::ObjectBoundingMode);
    barFill.setColorAt(0, QColor(QStringLiteral("#22D3EE")));
    barFill.setColorAt(1, QColor(QStringLiteral("#6366F1")));
    set->setBrush(barFill);
    set->setBorderColor(Qt::transparent);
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
    styleAxis(axisX);
    styleAxis(axisY);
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
    series->setHoleSize(0.55);
    if (payments.isEmpty()) {
        QPieSlice *slice = series->append(QStringLiteral("暂无数据"), 1);
        slice->setColor(QColor(255, 255, 255, 20));
        slice->setLabelColor(QColor(QStringLiteral("#94A3B8")));
        slice->setLabelVisible(true);
    } else {
        const QList<QColor> colors{QColor("#22D3EE"), QColor("#8B5CF6"), QColor("#34D399"), QColor("#FB923C")};
        int index = 0;
        for (const auto &value : payments) {
            const QJsonObject row = value.toObject();
            const QString method = row["method"].toString();
            const QString name = method == QStringLiteral("balance") ? QStringLiteral("会员余额")
                : method == QStringLiteral("cash") ? QStringLiteral("现金") : QStringLiteral("扫码");
            const double income = row["income"].toInteger() / 100.0;
            QPieSlice *slice = series->append(QStringLiteral("%1  %2元").arg(name).arg(income, 0, 'f', 2), income);
            slice->setColor(colors[index++ % colors.size()]);
            slice->setBorderColor(QColor(QStringLiteral("#111730")));
            slice->setBorderWidth(2);
            slice->setLabelColor(QColor(QStringLiteral("#CBD5E1")));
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