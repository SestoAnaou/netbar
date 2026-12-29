#include "mainwindow.h"
#include "protocol.h"
#include <QDateTime>
#include <QStatusBar>
#include <QTimer>
#include <QtWidgets>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    buildUi();

    connect(&m_socket, &QTcpSocket::readyRead, this, &MainWindow::onReadyRead);
    connect(&m_socket, &QTcpSocket::connected, this, &MainWindow::onConnected);
    connect(&m_socket, &QTcpSocket::disconnected, this, &MainWindow::onDisconnected);
    connect(&m_socket, &QTcpSocket::errorOccurred, this, [this] {
        m_connectionLabel->setText(QStringLiteral("连接异常：%1").arg(m_socket.errorString()));
    });

    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setInterval(5000);
    connect(m_refreshTimer, &QTimer::timeout, this, &MainWindow::refreshMachines);
    connectToServer();
}

void MainWindow::buildUi() {
    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    m_connectionLabel = new QLabel(QStringLiteral("正在连接服务端……"), central);
    layout->addWidget(m_connectionLabel);

    auto *tabs = new QTabWidget(central);
    layout->addWidget(tabs, 1);
    setCentralWidget(central);
    setWindowTitle(QStringLiteral("NetBar 网吧计时计费系统"));

    // 机位状态、上机登记和下机结算
    auto *machinePage = new QWidget(tabs);
    auto *machineLayout = new QVBoxLayout(machinePage);
    auto *machineActions = new QHBoxLayout;
    auto *refreshButton = new QPushButton(QStringLiteral("刷新"), machinePage);
    m_startButton = new QPushButton(QStringLiteral("上机登记"), machinePage);
    m_stopButton = new QPushButton(QStringLiteral("下机结算"), machinePage);
    machineActions->addWidget(refreshButton);
    machineActions->addWidget(m_startButton);
    machineActions->addWidget(m_stopButton);
    machineActions->addStretch();
    machineLayout->addLayout(machineActions);

    m_machineTable = new QTableWidget(machinePage);
    m_machineTable->setColumnCount(8);
    m_machineTable->setHorizontalHeaderLabels({QStringLiteral("机位"), QStringLiteral("状态"),
        QStringLiteral("单价(元/单元)"), QStringLiteral("用户"), QStringLiteral("开始时间"),
        QStringLiteral("已用时长"), QStringLiteral("当前费用(元)"), QStringLiteral("记录号")});
    m_machineTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_machineTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_machineTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_machineTable->setAlternatingRowColors(true);
    m_machineTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    machineLayout->addWidget(m_machineTable);
    tabs->addTab(machinePage, QStringLiteral("机位与结算"));

    connect(refreshButton, &QPushButton::clicked, this, [this] {
        refreshMembers();
        refreshMachines();
    });
    connect(m_startButton, &QPushButton::clicked, this, &MainWindow::startSession);
    connect(m_stopButton, &QPushButton::clicked, this, &MainWindow::stopSession);
    connect(m_machineTable, &QTableWidget::itemSelectionChanged, this, &MainWindow::updateActionButtons);
    updateActionButtons();

    // 会员开户和充值
    auto *memberPage = new QWidget(tabs);
    auto *memberLayout = new QVBoxLayout(memberPage);
    auto *memberActions = new QHBoxLayout;
    auto *addButton = new QPushButton(QStringLiteral("新增会员"), memberPage);
    m_rechargeButton = new QPushButton(QStringLiteral("充值"), memberPage);
    auto *refreshMembersButton = new QPushButton(QStringLiteral("刷新"), memberPage);
    memberActions->addWidget(addButton);
    memberActions->addWidget(m_rechargeButton);
    memberActions->addWidget(refreshMembersButton);
    memberActions->addStretch();
    memberLayout->addLayout(memberActions);

    m_memberTable = new QTableWidget(memberPage);
    m_memberTable->setColumnCount(3);
    m_memberTable->setHorizontalHeaderLabels({QStringLiteral("会员号"), QStringLiteral("姓名"), QStringLiteral("余额(元)")});
    m_memberTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_memberTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_memberTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_memberTable->setAlternatingRowColors(true);
    m_memberTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    memberLayout->addWidget(m_memberTable);
    tabs->addTab(memberPage, QStringLiteral("会员管理"));

    connect(addButton, &QPushButton::clicked, this, &MainWindow::addMember);
    connect(m_rechargeButton, &QPushButton::clicked, this, &MainWindow::rechargeMember);
    connect(refreshMembersButton, &QPushButton::clicked, this, &MainWindow::refreshMembers);
    connect(m_memberTable, &QTableWidget::itemSelectionChanged, this, [this] {
        m_rechargeButton->setEnabled(!selectedMember().isEmpty());
    });
    m_rechargeButton->setEnabled(false);

    // 营业报表：日、月、机位三个聚合维度
    auto *reportPage = new QWidget(tabs);
    auto *reportLayout = new QVBoxLayout(reportPage);
    auto *reportActions = new QHBoxLayout;
    m_fromDate = new QDateEdit(QDate::currentDate().addDays(-30), reportPage);
    m_toDate = new QDateEdit(QDate::currentDate(), reportPage);
    for (auto *edit : {m_fromDate, m_toDate}) {
        edit->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
        edit->setCalendarPopup(true);
    }
    auto *queryButton = new QPushButton(QStringLiteral("查询报表"), reportPage);
    reportActions->addWidget(new QLabel(QStringLiteral("开始日期"), reportPage));
    reportActions->addWidget(m_fromDate);
    reportActions->addWidget(new QLabel(QStringLiteral("结束日期"), reportPage));
    reportActions->addWidget(m_toDate);
    reportActions->addWidget(queryButton);
    reportActions->addStretch();
    reportLayout->addLayout(reportActions);

    m_reportTable = new QTableWidget(reportPage);
    m_reportTable->setColumnCount(5);
    m_reportTable->setHorizontalHeaderLabels({QStringLiteral("统计维度"), QStringLiteral("项目"),
        QStringLiteral("订单数"), QStringLiteral("收入(元)"), QStringLiteral("上机时长")});
    m_reportTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_reportTable->setAlternatingRowColors(true);
    m_reportTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    reportLayout->addWidget(m_reportTable);
    tabs->addTab(reportPage, QStringLiteral("营业报表"));
    connect(queryButton, &QPushButton::clicked, this, &MainWindow::refreshReport);

    // AI 只接收问题和报表，不直接访问数据库
    auto *aiPage = new QWidget(tabs);
    auto *aiLayout = new QVBoxLayout(aiPage);
    aiLayout->addWidget(new QLabel(QStringLiteral("结合左侧所选日期范围的营业报表提问："), aiPage));
    m_question = new QTextEdit(aiPage);
    m_question->setPlaceholderText(QStringLiteral("例如：总结近期营业情况，并给出提升收入的建议。"));
    m_question->setMaximumHeight(130);
    aiLayout->addWidget(m_question);
    m_aiButton = new QPushButton(QStringLiteral("发送给 AI"), aiPage);
    aiLayout->addWidget(m_aiButton, 0, Qt::AlignLeft);
    m_answer = new QTextBrowser(aiPage);
    m_answer->setPlaceholderText(QStringLiteral("AI 回答将显示在这里。首次使用请先在 AI 端配置 API 地址、密钥和模型。"));
    aiLayout->addWidget(m_answer, 1);
    tabs->addTab(aiPage, QStringLiteral("AI 助手"));
    connect(m_aiButton, &QPushButton::clicked, this, &MainWindow::askAi);
}

void MainWindow::connectToServer() {
    if (m_socket.state() == QAbstractSocket::UnconnectedState) {
        m_connectionLabel->setText(QStringLiteral("正在连接服务端……"));
        m_socket.connectToHost(QHostAddress::LocalHost, 9000);
    }
}

void MainWindow::onConnected() {
    m_buffer.clear();
    m_connectionLabel->setText(QStringLiteral("已连接服务端：本机 9000 端口"));
    m_refreshTimer->start();
    refreshMembers();
    refreshMachines();
    refreshReport();
}

void MainWindow::onDisconnected() {
    m_buffer.clear();
    m_pending.clear();
    m_refreshTimer->stop();
    m_aiButton->setEnabled(true);
    m_connectionLabel->setText(QStringLiteral("服务端未连接，2 秒后重试"));
    QTimer::singleShot(2000, this, &MainWindow::connectToServer);
}

void MainWindow::send(QJsonObject req, Callback callback) {
    if (m_socket.state() != QAbstractSocket::ConnectedState) {
        statusBar()->showMessage(QStringLiteral("请先启动服务端"), 4000);
        return;
    }
    const QString id = QString::number(m_nextId++);
    req["id"] = id;
    if (callback) m_pending[id] = std::move(callback);
    Protocol::send(&m_socket, req);
}

void MainWindow::onReadyRead() {
    m_buffer += m_socket.readAll();
    QJsonObject response;
    bool bad = false;
    while (Protocol::take(m_buffer, response, bad)) {
        const QString id = response["id"].toString();
        if (id.isEmpty()) {
            const QString event = response["event"].toString();
            if (event == QStringLiteral("low_balance")) {
                statusBar()->showMessage(QStringLiteral("记录 %1：余额不足，即将自动下机")
                    .arg(response["session_id"].toInt()), 8000);
            } else if (event == QStringLiteral("auto_stop")) {
                statusBar()->showMessage(QStringLiteral("记录 %1 已自动下机，费用 %2 元")
                    .arg(response["session_id"].toInt()).arg(money(response["fee"].toInteger())), 10000);
            }
            if (!event.isEmpty()) {
                refreshMembers();
                refreshMachines();
            }
            continue;
        }
        auto it = m_pending.find(id);
        if (it == m_pending.end()) continue;
        Callback callback = std::move(it.value());
        m_pending.erase(it);
        if (callback) callback(response);
    }
    if (bad) m_socket.abort();
}

void MainWindow::showError(const QJsonObject &response) {
    QMessageBox::warning(this, QStringLiteral("操作失败"), response["error"].toString(QStringLiteral("未知错误")));
}

void MainWindow::refreshMachines() {
    send({{"cmd", "machines"}}, [this](const QJsonObject &response) {
        if (!response["ok"].toBool()) { showError(response); return; }
        updateMachineTable(response["data"].toArray());
    });
}

void MainWindow::refreshMembers() {
    send({{"cmd", "members"}}, [this](const QJsonObject &response) {
        if (!response["ok"].toBool()) { showError(response); return; }
        updateMemberTable(response["data"].toArray());
    });
}

void MainWindow::updateMachineTable(const QJsonArray &machines) {
    const int selectedId = selectedMachine()["id"].toInt();
    m_machines = machines;
    m_machineTable->setRowCount(machines.size());
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    for (int row = 0; row < machines.size(); ++row) {
        const QJsonObject machine = machines[row].toObject();
        const bool active = machine["session_id"].isDouble();
        const int memberId = machine["member_id"].toInt();
        QString userName = active ? QStringLiteral("散客") : QStringLiteral("—");
        for (const auto &value : m_members) {
            const QJsonObject member = value.toObject();
            if (member["id"].toInt() == memberId && memberId > 0) {
                userName = member["name"].toString();
                break;
            }
        }
        const QStringList values = {
            QStringLiteral("%1 号机").arg(machine["id"].toInt()),
            active ? QStringLiteral("使用中") : QStringLiteral("空闲"),
            money(machine["unit_price"].toInteger()), userName,
            active ? dateTime(machine["start_time"].toInteger()) : QStringLiteral("—"),
            active ? duration(now - machine["start_time"].toInteger()) : QStringLiteral("—"),
            active ? money(machine["fee"].toInteger()) : QStringLiteral("—"),
            active ? QString::number(machine["session_id"].toInt()) : QStringLiteral("—")
        };
        for (int column = 0; column < values.size(); ++column) {
            auto *item = new QTableWidgetItem(values[column]);
            if (column == 0) item->setData(Qt::UserRole, machine["id"].toInt());
            if (column == 1) item->setForeground(active ? QColor(190, 60, 45) : QColor(35, 135, 75));
            m_machineTable->setItem(row, column, item);
        }
        if (machine["id"].toInt() == selectedId) m_machineTable->selectRow(row);
    }
    if (m_machineTable->currentRow() < 0 && machines.size() > 0) m_machineTable->selectRow(0);
    updateActionButtons();
}

void MainWindow::updateMemberTable(const QJsonArray &members) {
    const int selectedId = selectedMember()["id"].toInt();
    m_members = members;
    m_memberTable->setRowCount(members.size());
    for (int row = 0; row < members.size(); ++row) {
        const QJsonObject member = members[row].toObject();
        const QStringList values = {QString::number(member["id"].toInt()), member["name"].toString(),
                                    money(member["balance"].toInteger())};
        for (int column = 0; column < values.size(); ++column) {
            auto *item = new QTableWidgetItem(values[column]);
            if (column == 0) item->setData(Qt::UserRole, member["id"].toInt());
            m_memberTable->setItem(row, column, item);
        }
        if (member["id"].toInt() == selectedId) m_memberTable->selectRow(row);
    }
    m_rechargeButton->setEnabled(!selectedMember().isEmpty());
    updateMachineTable(m_machines);
}

QJsonObject MainWindow::selectedMachine() const {
    if (!m_machineTable || m_machineTable->currentRow() < 0) return {};
    QTableWidgetItem *item = m_machineTable->item(m_machineTable->currentRow(), 0);
    if (!item) return {};
    const int id = item->data(Qt::UserRole).toInt();
    for (const auto &value : m_machines) {
        const QJsonObject machine = value.toObject();
        if (machine["id"].toInt() == id) return machine;
    }
    return {};
}

QJsonObject MainWindow::selectedMember() const {
    if (!m_memberTable || m_memberTable->currentRow() < 0) return {};
    QTableWidgetItem *item = m_memberTable->item(m_memberTable->currentRow(), 0);
    if (!item) return {};
    const int id = item->data(Qt::UserRole).toInt();
    for (const auto &value : m_members) {
        const QJsonObject member = value.toObject();
        if (member["id"].toInt() == id) return member;
    }
    return {};
}

void MainWindow::updateActionButtons() {
    const QJsonObject machine = selectedMachine();
    const bool selected = !machine.isEmpty();
    const bool active = machine["session_id"].isDouble();
    m_startButton->setEnabled(selected && !active);
    m_stopButton->setEnabled(selected && active);
}

void MainWindow::startSession() {
    const QJsonObject machine = selectedMachine();
    if (machine.isEmpty() || machine["session_id"].isDouble()) return;

    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("上机登记 — %1 号机").arg(machine["id"].toInt()));
    auto *layout = new QFormLayout(&dialog);
    auto *users = new QComboBox(&dialog);
    users->addItem(QStringLiteral("散客（下机时现金/扫码支付）"), 0);
    for (const auto &value : m_members) {
        const QJsonObject member = value.toObject();
        users->addItem(QStringLiteral("%1（余额 %2 元）").arg(member["name"].toString(),
            money(member["balance"].toInteger())), member["id"].toInt());
    }
    layout->addRow(QStringLiteral("用户"), users);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("开始计费"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    layout->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) return;

    send({{"cmd", "start"}, {"machine_id", machine["id"].toInt()}, {"member_id", users->currentData().toInt()}},
        [this](const QJsonObject &response) {
            if (!response["ok"].toBool()) { showError(response); return; }
            statusBar()->showMessage(QStringLiteral("上机成功，记录号：%1").arg(response["data"].toInt()), 5000);
            refreshMembers();
            refreshMachines();
        });
}

void MainWindow::stopSession() {
    const QJsonObject machine = selectedMachine();
    if (!machine["session_id"].isDouble()) return;
    QString method = QStringLiteral("balance");
    if (machine["member_id"].toInt() == 0) {
        bool accepted = false;
        const QString payment = QInputDialog::getItem(this, QStringLiteral("散客结算"),
            QStringLiteral("请选择模拟支付方式"), {QStringLiteral("现金"), QStringLiteral("扫码")}, 0, false, &accepted);
        if (!accepted) return;
        method = payment == QStringLiteral("现金") ? QStringLiteral("cash") : QStringLiteral("qrcode");
    }

    send({{"cmd", "stop"}, {"session_id", machine["session_id"].toInt()}, {"method", method}},
        [this](const QJsonObject &response) {
            if (!response["ok"].toBool()) { showError(response); return; }
            const qint64 fee = response["data"].toObject()["fee"].toInteger();
            QMessageBox::information(this, QStringLiteral("结算完成"), QStringLiteral("本次费用：%1 元").arg(money(fee)));
            refreshMembers();
            refreshMachines();
            refreshReport();
        });
}

void MainWindow::addMember() {
    bool accepted = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("新增会员"), QStringLiteral("姓名"),
        QLineEdit::Normal, {}, &accepted).trimmed();
    if (!accepted || name.isEmpty()) return;
    send({{"cmd", "add_member"}, {"name", name}}, [this](const QJsonObject &response) {
        if (!response["ok"].toBool()) { showError(response); return; }
        refreshMembers();
    });
}

void MainWindow::rechargeMember() {
    const QJsonObject member = selectedMember();
    if (member.isEmpty()) return;
    bool accepted = false;
    const double yuan = QInputDialog::getDouble(this, QStringLiteral("会员充值"),
        QStringLiteral("%1 的充值金额（元）").arg(member["name"].toString()), 100.0, 0.01, 10000.0, 2, &accepted);
    if (!accepted) return;
    send({{"cmd", "recharge"}, {"member_id", member["id"].toInt()}, {"amount", qRound64(yuan * 100)}},
        [this](const QJsonObject &response) {
            if (!response["ok"].toBool()) { showError(response); return; }
            refreshMembers();
        });
}

void MainWindow::refreshReport() {
    const qint64 from = QDateTime(m_fromDate->date(), QTime(0, 0)).toSecsSinceEpoch();
    const qint64 to = QDateTime(m_toDate->date(), QTime(23, 59, 59)).toSecsSinceEpoch();
    send({{"cmd", "report"}, {"from", from}, {"to", to}}, [this](const QJsonObject &response) {
        if (!response["ok"].toBool()) { showError(response); return; }
        updateReportTable(response["data"].toObject());
    });
}

void MainWindow::updateReportTable(const QJsonObject &report) {
    m_reportTable->setRowCount(0);
    auto append = [this](const QString &dimension, const QJsonArray &rows, const QString &nameKey, bool hasDuration) {
        for (const auto &value : rows) {
            const QJsonObject row = value.toObject();
            const int index = m_reportTable->rowCount();
            m_reportTable->insertRow(index);
            QString name = row[nameKey].toString();
            if (nameKey == QStringLiteral("machine_id")) name = QStringLiteral("%1 号机").arg(row[nameKey].toInt());
            const QStringList values = {dimension, name, QString::number(row["orders"].toInt()),
                money(row["income"].toInteger()), hasDuration ? duration(row["seconds"].toInteger()) : QStringLiteral("—")};
            for (int column = 0; column < values.size(); ++column)
                m_reportTable->setItem(index, column, new QTableWidgetItem(values[column]));
        }
    };
    append(QStringLiteral("按日"), report["daily"].toArray(), QStringLiteral("day"), false);
    append(QStringLiteral("按月"), report["monthly"].toArray(), QStringLiteral("month"), false);
    append(QStringLiteral("按机位"), report["machines"].toArray(), QStringLiteral("machine_id"), true);
    if (m_reportTable->rowCount() == 0) statusBar()->showMessage(QStringLiteral("所选日期范围内暂无已结算账单"), 5000);
}

void MainWindow::askAi() {
    const QString question = m_question->toPlainText().trimmed();
    if (question.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("请输入问题"), 3000);
        return;
    }
    const qint64 from = QDateTime(m_fromDate->date(), QTime(0, 0)).toSecsSinceEpoch();
    const qint64 to = QDateTime(m_toDate->date(), QTime(23, 59, 59)).toSecsSinceEpoch();
    m_aiButton->setEnabled(false);
    m_answer->setPlainText(QStringLiteral("正在请求 AI，请稍候……"));
    send({{"cmd", "ask_ai"}, {"question", question}, {"from", from}, {"to", to}},
        [this](const QJsonObject &response) {
            m_aiButton->setEnabled(true);
            if (!response["ok"].toBool()) {
                m_answer->setPlainText(QStringLiteral("请求失败：%1").arg(response["error"].toString()));
                return;
            }
            m_answer->setPlainText(response["data"].toObject()["answer"].toString());
        });
}

QString MainWindow::money(qint64 fen) {
    return QStringLiteral("%1.%2").arg(fen / 100).arg(fen % 100, 2, 10, QChar('0'));
}

QString MainWindow::duration(qint64 seconds) {
    if (seconds < 0) seconds = 0;
    const qint64 hours = seconds / 3600;
    const qint64 minutes = seconds % 3600 / 60;
    const qint64 secs = seconds % 60;
    return QStringLiteral("%1:%2:%3").arg(hours, 2, 10, QChar('0'))
        .arg(minutes, 2, 10, QChar('0')).arg(secs, 2, 10, QChar('0'));
}

QString MainWindow::dateTime(qint64 seconds) {
    return QDateTime::fromSecsSinceEpoch(seconds).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}
