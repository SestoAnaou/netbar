#include "mainwindow.h"
#include "widgets/components.h"
#include "theme.h"
using namespace UiParts;

namespace {
// 统计数字滚动：600ms OutCubic，从当前值过渡到目标值；每个 QLabel 复用一条动画。
void rollStat(QLabel *label, double target, const std::function<QString(double)> &format) {
    auto *anim = label->findChild<QVariantAnimation *>(QStringLiteral("rollAnim"));
    if (!anim) {
        anim = new QVariantAnimation(label);
        anim->setObjectName(QStringLiteral("rollAnim"));
        anim->setDuration(600);
        anim->setEasingCurve(QEasingCurve::OutCubic);
        QObject::connect(anim, &QVariantAnimation::valueChanged, label, [label, format](const QVariant &value) {
            label->setText(format(value.toDouble()));
        });
        QObject::connect(anim, &QVariantAnimation::finished, label, [label, format] {
            label->setText(format(label->property("rollValue").toDouble()));
        });
    }
    anim->stop();
    anim->setStartValue(label->property("rollValue").toDouble());
    anim->setEndValue(target);
    label->setProperty("rollValue", target);
    anim->start();
}
}

QWidget *MainWindow::createDashboardPage() {
    auto *page = new QWidget(this);
    auto *layout = pageLayout(page);
    auto *top = new QHBoxLayout;
    top->addWidget(pageHeader("营业总览", "实时运营与今日收款", page), 1);
    m_dashboardUpdated = new QLabel;
    m_dashboardUpdated->setObjectName("hintLabel");
    top->addWidget(m_dashboardUpdated);
    auto *recharge = new QPushButton("会员充值");
    auto *start = new QPushButton("＋  快速上机");
    start->setProperty("primary", true);
    top->addWidget(recharge);
    top->addWidget(start);
    connect(recharge, &QPushButton::clicked, this, [this] {
        m_navigation->setCurrentRow(2);
        m_memberTableSearch->setFocus();
        m_memberTableSearch->selectAll();
    });
    connect(start, &QPushButton::clicked, this, [this] {
        for (const auto &v : m_machines) {
            auto m = v.toObject();
            if (!m["session_id"].isDouble()) { openMachine(m["id"].toInt()); return; }
        }
        notify("暂无可用机位", "warning");
    });
    layout->addLayout(top);
    auto *stats = new QHBoxLayout;
    auto *hero = createStatCard("今日收入", &m_todayIncomeValue, "hero");
    m_comparison = new QLabel("等待账单数据");
    m_comparison->setObjectName("hintLabel");
    hero->layout()->addWidget(m_comparison);
    stats->addWidget(hero, 3);
    stats->addWidget(createStatCard("在线机位", &m_onlineValue, "green"), 2);
    stats->addWidget(createStatCard("机位利用率", &m_utilizationValue, "purple"), 2);
    layout->addLayout(stats);

    auto *body = new QGridLayout;
    body->setSpacing(16);
    body->setColumnStretch(0, 3);
    body->setColumnStretch(1, 2);
    body->setRowStretch(0, 3);
    body->setRowStretch(1, 2);
    m_dashboardTrendChart = createChartView(page);
    body->addWidget(chartCard(m_dashboardTrendChart, page), 0, 0);
    auto *live = section("实时机位", page);
    auto *legend = new QLabel("<font color='#66DFAE'>● 使用中</font>　<font color='#A1A8B6'>● 空闲</font>　<font color='#FFC468'>● 余额不足</font>");
    live->addWidget(legend);
    auto *tiles = new QGridLayout;
    for (int id = 1; id <= 12; ++id) {
        auto *tile = new QPushButton(QString("%1").arg(id, 2, 10, QChar('0')));
        tile->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        tile->setIcon(lineIcon(1));
        tile->setIconSize(QSize(20,20));
        tile->setEnabled(false);
        tiles->addWidget(tile, (id-1)/4, (id-1)%4);
        m_tiles.append(tile);
        connect(tile, &QPushButton::clicked, this, [this,id] { openMachine(id); });
    }
    live->addLayout(tiles, 1);
    body->addWidget(live->parentWidget(), 0, 1);
    auto *orders = section("最近订单", page);
    m_recent = new QTableWidget(0, 5);
    m_recent->setHorizontalHeaderLabels({"机位","用户","支付方式","实收","结算时间"});
    m_recent->verticalHeader()->hide();
    m_recent->horizontalHeader()->setMinimumSectionSize(50);
    m_recent->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_recent->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_recent->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_recent->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_recent->setShowGrid(false);
    m_recent->verticalHeader()->setDefaultSectionSize(32);
    orders->addWidget(m_recent);
    body->addWidget(orders->parentWidget(), 1, 0);
    auto *alerts = section("待处理提醒", page);
    m_alerts = new QListWidget;
    m_alerts->setObjectName("alerts");
    alerts->addWidget(m_alerts);
    connect(m_alerts, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        const int id = item->data(Qt::UserRole).toInt();
        if (id) { openMachine(id); m_machineRechargeAmount->setFocus(); }
    });
    body->addWidget(alerts->parentWidget(), 1, 1);
    layout->addLayout(body, 1);
    return page;
}

void MainWindow::refreshDashboard() {
    send({{"cmd","dashboard"}}, [this](const QJsonObject &response) {
        if (!response["ok"].toBool()) { showError(response); return; }
        updateDashboard(response["data"].toObject());
    });
}

void MainWindow::updateDashboard(const QJsonObject &report) {

    QJsonArray points;
    QVariantList curve{0};
    qint64 total = 0;
    for (int h=0; h<=QTime::currentTime().hour(); ++h) {
        for (const auto &v : report["hourly"].toArray()) {
            const auto row = v.toObject();
            if (row["hour"].toString().toInt()==h) total += row["income"].toInteger();
        }
        curve.append(total);
        points.append(QJsonObject{{"hour", h}, {"income", total}});
    }
    m_todayIncomeValue->parentWidget()->setProperty("curve",curve);
    m_todayIncomeValue->parentWidget()->update();
    updateLineChart(m_dashboardTrendChart, points, "今日累计收入（元）");
    rollStat(m_todayIncomeValue, total/100.0, [](double v){ return QString("¥ %1").arg(v,0,'f',2); });
    const auto previous = report["previous"].toInteger();
    m_comparison->setText(previous ? QString("较昨日同期  %1%2%").arg(total>=previous ? "+" : "").arg((total-previous)*100.0/previous,0,'f',1)
                                    : QString("昨日同期暂无收入"));
    m_memberStats[2]->setText("¥ " + money(report["recharged"].toInteger()));
    const auto recent = report["recent"].toArray();
    m_recent->setRowCount(qMax(1,int(recent.size())));
    m_recent->clearContents();
    if (recent.isEmpty()) m_recent->setItem(0,0,new QTableWidgetItem("暂无订单"));
    for (int i=0; i<recent.size(); ++i) {
        auto row = recent[i].toObject();
        auto method = row["method"].toString();
        QStringList fields{QString::number(row["machine_id"].toInt())+" 号", row["name"].toString(),
            method=="balance" ? "会员余额" : method=="cash" ? "现金" : "扫码", "¥ "+money(row["amount"].toInteger()),
            QDateTime::fromSecsSinceEpoch(row["paid_time"].toInteger()).toString("MM-dd HH:mm")};
        for (int j=0; j<fields.size(); ++j) m_recent->setItem(i,j,new QTableWidgetItem(fields[j]));
    }
    updateDashboardStats();
    m_dashboardUpdated->setText(QStringLiteral("更新于 %1").arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"))));
}

void MainWindow::updateDashboardStats() {
    int active = 0, warnings = 0;
    m_alerts->clear();
    for (const auto &v : m_machines) {
        auto machine = v.toObject();
        const int id = machine["id"].toInt();
        const bool busy = machine["session_id"].isDouble(), low = isLowBalance(machine);
        active += busy;
        if (low) {
            ++warnings;
            auto *entry = new QListWidgetItem(QString("⚠   %1 号机    余额不足      充值  ›").arg(id), m_alerts);
            entry->setData(Qt::UserRole,id);
        }
        if (id<1 || id>m_tiles.size()) continue;
        auto *tile = m_tiles[id-1];
        tile->setEnabled(true);
        tile->setToolTip(machine["area"].toString() + " · " + (low ? "余额不足" : busy ? "使用中" : "空闲"));
        const QString fg = low ? "#FFC468" : busy ? "#69E4B5" : "#A5ADBC";
        const QString bg = low ? "#34291B" : busy ? "#132C26" : "#20232C";
        tile->setStyleSheet(QString("QPushButton{padding:4px;font-size:18px;font-weight:600;color:%1;background:%2;border:1px solid %1} QPushButton:hover{border:2px solid #B7A0FF}").arg(fg,bg));
    }
    if (!warnings) {
        auto *empty = new QListWidgetItem("暂无余额预警",m_alerts);
        empty->setFlags(Qt::NoItemFlags);
    }
    m_machineCounts->setText(QString("空闲  %1      使用中  %2      余额不足  %3").arg(m_machines.size()-active).arg(active-warnings).arg(warnings));
    for (auto *metric : {m_onlineValue, m_utilizationValue}) {
        metric->parentWidget()->setProperty("busy",active);
        metric->parentWidget()->update();
    }
    m_onlineValue->setText(QString("%1 / %2").arg(active).arg(m_machines.size()));
    const double utilization = m_machines.isEmpty() ? 0.0 : active * 100.0 / m_machines.size();
    rollStat(m_utilizationValue, utilization, [](double value) {
        return QStringLiteral("%1%").arg(value, 0, 'f', 1);
    });
}

