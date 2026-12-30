#include "mainwindow.h"
#include "widgets/components.h"
#include "theme.h"
using namespace UiParts;

QWidget *MainWindow::createReportsPage() {
    auto *page = new QWidget(this);
    auto *layout = pageLayout(page);
    auto *top = new QHBoxLayout;
    top->addWidget(pageHeader(QStringLiteral("营业报表"), QStringLiteral("按日、月、机位分析收入、订单和上机时长"), page), 1);
    m_exportButton = new QPushButton(QStringLiteral("导出 CSV"), page);
    auto *history=new QPushButton("交易流水");
    connect(history,&QPushButton::clicked,this,[this]{showHistory();});
    top->addWidget(history,0,Qt::AlignTop);
    top->addWidget(m_exportButton, 0, Qt::AlignTop);
    layout->addLayout(top);

    auto *controls = new QFrame(page);
    controls->setObjectName(QStringLiteral("card"));
    auto *controlLayout = new QHBoxLayout(controls);
    controlLayout->setContentsMargins(20, 14, 20, 14);
    m_reportRangeCombo = new QComboBox(controls);
    m_reportRangeCombo->addItems({QStringLiteral("最近 7 天"), QStringLiteral("最近 30 天"),
                                  QStringLiteral("本月"), QStringLiteral("全部记录"), QStringLiteral("今日"), QStringLiteral("自定义")});
    m_reportRangeCombo->setCurrentIndex(1);
    m_fromDate = new QDateEdit(QDate::currentDate().addDays(-29), controls);
    m_toDate = new QDateEdit(QDate::currentDate(), controls);
    for (auto *edit : {m_fromDate, m_toDate}) {
        edit->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
        edit->setCalendarPopup(true);
    }
    auto *query = new QPushButton(QStringLiteral("查询"), controls);
    query->setProperty("primary", true);
    controlLayout->addWidget(m_reportRangeCombo);
    controlLayout->addWidget(m_fromDate);
    controlLayout->addWidget(new QLabel(QStringLiteral("至"), controls));
    controlLayout->addWidget(m_toDate);
    controlLayout->addWidget(query);
    controlLayout->addStretch();
    m_creditSummary=new QLabel;
    m_creditSummary->setObjectName("hintLabel");
    controlLayout->addWidget(m_creditSummary);
    layout->addWidget(controls);

    for (auto *date : {m_fromDate, m_toDate})
        connect(date, &QDateEdit::dateChanged, this, [this] {
            QSignalBlocker blocker(m_reportRangeCombo);
            m_reportRangeCombo->setCurrentIndex(5);
        });
    auto *stats = new QHBoxLayout;
    const QStringList labels{"营业收入","订单数量","上机时长","平均客单价"};
    for (int i=0; i<4; ++i)
        stats->addWidget(createStatCard(labels[i], &m_reportStats[i], i ? "" : "hero"));
    layout->addLayout(stats);
    auto *charts = new QHBoxLayout;
    charts->setSpacing(16);
    m_reportTrendChart = createChartView(page);
    m_reportPaymentChart = createChartView(page);
    charts->addWidget(chartCard(m_reportTrendChart, page), 3);
    charts->addWidget(chartCard(m_reportPaymentChart, page), 2);
    layout->addLayout(charts, 1);

    m_reportEmpty = createEmptyState(QStringLiteral(":/netbar/images/empty_report.png"),
        QStringLiteral("当前范围暂无已结算账单"), QStringLiteral("可以调整日期范围，或先完成一笔下机结算"), page);
    m_reportEmpty->hide();
    auto *bottom = new QHBoxLayout;
    m_ranking = createChartView(page);
    bottom->addWidget(chartCard(m_ranking, page), 2);
    bottom->addWidget(m_reportEmpty, 3);
    m_reportTable = new QTableWidget(page);
    m_reportTable->setColumnCount(5);
    m_reportTable->setHorizontalHeaderLabels({QStringLiteral("统计维度"), QStringLiteral("项目"),
        QStringLiteral("订单数"), QStringLiteral("收入（元）"), QStringLiteral("上机时长")});
    m_reportTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_reportTable->setAlternatingRowColors(true);
    m_reportTable->verticalHeader()->hide();
    m_reportTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_reportTable->setShowGrid(false);
    m_reportTable->verticalHeader()->setDefaultSectionSize(36);
    bottom->addWidget(m_reportTable, 3);
    layout->addLayout(bottom, 1);

    connect(query, &QPushButton::clicked, this, &MainWindow::refreshReport);
    connect(m_exportButton, &QPushButton::clicked, this, &MainWindow::exportReport);
    connect(m_reportRangeCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index == 5) return;
        const QDate today = QDate::currentDate();
        QSignalBlocker blocker(m_reportRangeCombo);
        m_toDate->setDate(today);
        if (index == 0) m_fromDate->setDate(today.addDays(-6));
        else if (index == 1) m_fromDate->setDate(today.addDays(-29));
        else if (index == 2) m_fromDate->setDate(QDate(today.year(), today.month(), 1));
        else if (index == 4) m_fromDate->setDate(today);
        else m_fromDate->setDate(QDate(2000, 1, 1));
        m_reportRangeCombo->setCurrentIndex(index);
        refreshReport();
    });
    updateLineChart(m_reportTrendChart, {}, QStringLiteral("收入趋势"));
    updatePaymentChart(m_reportPaymentChart, {}, QStringLiteral("支付方式占比"));
    return page;
}

void MainWindow::refreshReport() {
    if (m_fromDate->date() > m_toDate->date()) {
        notify(QStringLiteral("开始日期不能晚于结束日期"), QStringLiteral("warning"));
        return;
    }
    const qint64 from = QDateTime(m_fromDate->date(), QTime(0, 0)).toSecsSinceEpoch();
    const qint64 to = QDateTime(m_toDate->date(), QTime(23, 59, 59)).toSecsSinceEpoch();
    send({{"cmd", "report"}, {"from", from}, {"to", to}}, [this](const QJsonObject &response) {
        if (!response["ok"].toBool()) { showError(response); return; }
        m_report = response["data"].toObject();
        updateReport();
    });
}

void MainWindow::updateReport() {
    qint64 income=0, count=0, seconds=0;
    for (const auto &v : m_report["daily"].toArray()) {
        const auto row = v.toObject();
        income += row["income"].toInteger();
        count += row["orders"].toInteger();
        seconds += row["seconds"].toInteger();
    }
    auto credits=m_report["credits"].toArray();
    if (!credits.isEmpty()) {
        auto r=credits.first().toObject();
        m_creditSummary->setText("实充 ¥ "+money(r["paid"].toInteger())+"    赠送 ¥ "+money(r["gifted"].toInteger()));
    }
    m_reportStats[0]->setText("¥ "+money(income));
    m_reportStats[1]->setText(QString::number(count));
    m_reportStats[2]->setText(duration(seconds));
    m_reportStats[3]->setText(count ? "¥ "+money(qRound64(double(income)/count)) : "—");
    updateMachineChart(m_ranking, m_report["machines"].toArray(), "机位收入排行（元）");
    m_reportTable->setRowCount(0);
    auto append = [this](const QString &dimension, const QJsonArray &rows, const QString &nameKey) {
        for (const auto &value : rows) {
            const QJsonObject row = value.toObject();
            const int index = m_reportTable->rowCount();
            m_reportTable->insertRow(index);
            QString name = row[nameKey].toString();
            if (nameKey == QStringLiteral("machine_id")) name = QStringLiteral("%1 号机").arg(row[nameKey].toInt());
            const QStringList values{dimension, name, QString::number(row["orders"].toInt()),
                money(row["income"].toInteger()), duration(row["seconds"].toInteger())};
            for (int column = 0; column < values.size(); ++column)
                m_reportTable->setItem(index, column, new QTableWidgetItem(values[column]));
        }
    };
    append(QStringLiteral("按日"), m_report["daily"].toArray(), QStringLiteral("day"));
    append(QStringLiteral("按月"), m_report["monthly"].toArray(), QStringLiteral("month"));
    append(QStringLiteral("按机位"), m_report["machines"].toArray(), QStringLiteral("machine_id"));
    const bool empty = m_reportTable->rowCount() == 0;
    m_reportEmpty->setVisible(empty);
    m_reportTable->setVisible(!empty);
    m_exportButton->setEnabled(!empty);
    updateLineChart(m_reportTrendChart, m_report["daily"].toArray(), QStringLiteral("收入趋势"));
    updatePaymentChart(m_reportPaymentChart, m_report["payments"].toArray(), QStringLiteral("支付方式占比"));
}

void MainWindow::exportReport() {
    if (m_reportTable->rowCount() == 0) { notify(QStringLiteral("当前没有可导出的报表数据"), QStringLiteral("warning")); return; }
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("导出营业报表"),
        QDir::homePath() + QStringLiteral("/NetBar营业报表.csv"), QStringLiteral("CSV 文件 (*.csv)"));
    if (path.isEmpty()) return;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        notify(QStringLiteral("无法写入文件：%1").arg(file.errorString()), QStringLiteral("error"));
        return;
    }
    QTextStream stream(&file);
    stream.setEncoding(QStringConverter::Utf8);
    stream << QChar(0xFEFF);
    auto escape = [](QString value) {
        value.replace("\"", "\"\"");
        return QStringLiteral("\"%1\"").arg(value);
    };
    QStringList headers;
    for (int column = 0; column < m_reportTable->columnCount(); ++column)
        headers << escape(m_reportTable->horizontalHeaderItem(column)->text());
    stream << headers.join(',') << '\n';
    for (int row = 0; row < m_reportTable->rowCount(); ++row) {
        QStringList values;
        for (int column = 0; column < m_reportTable->columnCount(); ++column)
            values << escape(m_reportTable->item(row, column)->text());
        stream << values.join(',') << '\n';
    }
    file.close();
    notify(QStringLiteral("报表已导出为 CSV 文件"), QStringLiteral("success"));
}

