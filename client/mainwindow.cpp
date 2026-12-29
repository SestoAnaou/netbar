#include "mainwindow.h"
#include "floorplanwidget.h"
#include "machinecard.h"
#include "protocol.h"
#include "theme.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSet>
#include <QStringConverter>
#include <QTextDocument>
#include <QTextStream>
#include <QTimer>
#include <QtWidgets>

namespace {
// QTextDocument 负责 CommonMark/GitHub 风格 Markdown；只取 body 内容嵌入现有聊天气泡。
// 用户输入、加载中和错误消息不走这里，仍按纯文本转义，避免把提示语误当成 Markdown。
QString markdownFragment(const QString &markdown) {
    QTextDocument document;
    document.setMarkdown(markdown);
    const QString html = document.toHtml();
    const int bodyTag = html.indexOf(QStringLiteral("<body"), 0, Qt::CaseInsensitive);
    const int start = bodyTag >= 0 ? html.indexOf(QLatin1Char('>'), bodyTag) + 1 : -1;
    const int end = html.lastIndexOf(QStringLiteral("</body>"), -1, Qt::CaseInsensitive);
    if (start > 0 && end > start) return html.mid(start, end - start).trimmed();
    QString fallback = markdown.toHtmlEscaped();
    fallback.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
    return fallback;
}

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

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    applyStyle();
    buildUi();
    m_aiTypingTimer = new QTimer(this);
    m_aiTypingTimer->setInterval(24);
    connect(m_aiTypingTimer, &QTimer::timeout, this, &MainWindow::advanceAiTyping);

    connect(&m_socket, &QTcpSocket::readyRead, this, &MainWindow::onReadyRead);
    connect(&m_socket, &QTcpSocket::connected, this, &MainWindow::onConnected);
    connect(&m_socket, &QTcpSocket::disconnected, this, &MainWindow::onDisconnected);

    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setInterval(5000);
    connect(m_refreshTimer, &QTimer::timeout, this, [this] {
        refreshStatus();
        refreshMembers();
        refreshMachines();
    });
    m_clockTimer = new QTimer(this);
    m_clockTimer->setInterval(1000);
    connect(m_clockTimer, &QTimer::timeout, this, &MainWindow::updateElapsedTimes);
    m_clockTimer->start();
    m_dashboardTimer = new QTimer(this);
    m_dashboardTimer->setInterval(30000);
    connect(m_dashboardTimer, &QTimer::timeout, this, &MainWindow::refreshDashboard);
    m_noticeTimer = new QTimer(this);
    m_noticeTimer->setSingleShot(true);
    connect(m_noticeTimer, &QTimer::timeout, m_noticeLabel, &QLabel::hide);
    // 连接失败时不会发出 disconnected，因此按状态变化安排重连
    connect(&m_socket, &QTcpSocket::stateChanged, this, [this](QAbstractSocket::SocketState state) {
        if (state == QAbstractSocket::UnconnectedState)
            QTimer::singleShot(2000, this, &MainWindow::connectToServer);
    });
    connectToServer();
}

void MainWindow::connectToServer() {
    if (m_socket.state() == QAbstractSocket::UnconnectedState) {
        m_connectionLabel->setText(QStringLiteral("● 服务端连接中"));
        m_connectionLabel->setProperty("state", "connecting");
        m_socket.connectToHost(QHostAddress::LocalHost, 9000);
    }
}

void MainWindow::onConnected() {
    m_buffer.clear();
    m_connectionLabel->setText(QStringLiteral("● 服务端已连接"));
    m_connectionLabel->setProperty("state", "online");
    m_connectionLabel->style()->unpolish(m_connectionLabel);
    m_connectionLabel->style()->polish(m_connectionLabel);
    m_staleLabel->hide();
    m_refreshTimer->start();
    m_dashboardTimer->start();
    refreshStatus();
    refreshMembers();
    refreshMachines();
    refreshDashboard();
    refreshReport();
}

void MainWindow::onDisconnected() {
    m_buffer.clear();
    m_pending.clear();
    m_refreshTimer->stop();
    m_dashboardTimer->stop();
    m_connectionLabel->setText(QStringLiteral("● 服务端未连接，正在重试"));
    m_connectionLabel->setProperty("state", "offline");
    m_connectionLabel->style()->unpolish(m_connectionLabel);
    m_connectionLabel->style()->polish(m_connectionLabel);
    m_aiConnectionLabel->setText(QStringLiteral("● AI 状态未知"));
    m_aiConnectionLabel->setProperty("state", "offline");
    m_aiStatusLabel->setText(QStringLiteral("服务端断开，AI 状态未知"));
    m_staleLabel->show();
    if (m_aiRequestActive) {
        for (int i = m_chatMessages.size() - 1; i >= 0; --i) {
            if (m_chatMessages[i]["state"].toString() == QStringLiteral("loading")) {
                m_chatMessages[i]["content"] = QStringLiteral("连接中断，请在服务端恢复后重试。");
                m_chatMessages[i]["state"] = QStringLiteral("error");
                break;
            }
        }
        m_aiRequestActive = false;
        m_aiButton->setEnabled(true);
        m_retryButton->setEnabled(true);
        renderChat();
    }
}

bool MainWindow::send(QJsonObject req, Callback callback) {
    if (m_socket.state() != QAbstractSocket::ConnectedState) {
        notify(QStringLiteral("服务端未连接，请稍后重试"), QStringLiteral("warning"));
        return false;
    }
    const QString id = QString::number(m_nextId++);
    req["id"] = id;
    if (callback) m_pending[id] = std::move(callback);
    Protocol::send(&m_socket, req);
    return true;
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
                notify(QStringLiteral("记录 %1 余额不足，系统将在当前计费单元结束后自动下机")
                    .arg(response["session_id"].toInt()), QStringLiteral("warning"));
                refreshMembers();
                refreshMachines();
            } else if (event == QStringLiteral("auto_stop")) {
                notify(QStringLiteral("记录 %1 已自动下机，结算费用 %2 元")
                    .arg(response["session_id"].toInt()).arg(money(response["fee"].toInteger())), QStringLiteral("success"));
                refreshMembers();
                refreshMachines();
                refreshDashboard();
                refreshReport();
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

void MainWindow::refreshStatus() {
    send({{"cmd", "status"}}, [this](const QJsonObject &response) {
        if (!response["ok"].toBool()) return;
        const bool connected = response["data"].toObject()["ai_connected"].toBool();
        m_aiConnectionLabel->setText(connected ? QStringLiteral("● AI 端已连接") : QStringLiteral("● AI 端未连接"));
        m_aiConnectionLabel->setProperty("state", connected ? "online" : "offline");
        m_aiConnectionLabel->style()->unpolish(m_aiConnectionLabel);
        m_aiConnectionLabel->style()->polish(m_aiConnectionLabel);
        if (m_aiTypingTimer && m_aiTypingTimer->isActive()) {
            m_aiStatusLabel->setText(QStringLiteral("AI 正在逐字输入……"));
        } else {
            m_aiStatusLabel->setText(connected ? QStringLiteral("AI 端已连接，可发送问题")
                : QStringLiteral("AI 端未连接，基础计费功能不受影响"));
        }
    });
}

void MainWindow::notify(const QString &message, const QString &kind) {
    m_noticeLabel->setText(message);
    m_noticeLabel->setProperty("kind", kind);
    m_noticeLabel->style()->unpolish(m_noticeLabel);
    m_noticeLabel->style()->polish(m_noticeLabel);
    m_noticeLabel->show();
    if (m_noticeTimer) m_noticeTimer->start(6500);
}

void MainWindow::showError(const QJsonObject &response) {
    notify(response["error"].toString(QStringLiteral("操作失败，请稍后重试")), QStringLiteral("error"));
}

void MainWindow::refreshDashboard() {
    const qint64 from = QDateTime(QDate::currentDate(), QTime(0, 0)).toSecsSinceEpoch();
    const qint64 to = QDateTime(QDate::currentDate(), QTime(23, 59, 59)).toSecsSinceEpoch();
    send({{"cmd", "report"}, {"from", from}, {"to", to}}, [this](const QJsonObject &response) {
        if (!response["ok"].toBool()) { showError(response); return; }
        updateDashboard(response["data"].toObject());
    });
}

void MainWindow::refreshMachines() {
    send({{"cmd", "machines"}}, [this](const QJsonObject &response) {
        if (!response["ok"].toBool()) { showError(response); return; }
        m_machines = response["data"].toArray();
        if (m_selectedMachineId == 0 && !m_machines.isEmpty())
            m_selectedMachineId = m_machines.first().toObject()["id"].toInt();
        updateMachineCards();
        updateDashboardStats();
    });
}

void MainWindow::refreshMembers() {
    send({{"cmd", "members"}}, [this](const QJsonObject &response) {
        if (!response["ok"].toBool()) { showError(response); return; }
        m_members = response["data"].toArray();
        updateMemberTable();
        updateMemberCombo();
        updateMachineCards();
        updateDashboardStats();
    });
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

void MainWindow::updateDashboard(const QJsonObject &report) {
    m_dashboardReport = report;
    updateLineChart(m_dashboardTrendChart, report["daily"].toArray(), QStringLiteral("今日收入趋势"));
    updateMachineChart(m_dashboardMachineChart, report["machines"].toArray(), QStringLiteral("今日机位收入排行"));
    updateDashboardStats();
    m_dashboardUpdated->setText(QStringLiteral("更新于 %1").arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"))));
}

void MainWindow::updateDashboardStats() {
    qint64 income = 0;
    qint64 seconds = 0;
    const QString today = QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd"));
    for (const auto &value : m_dashboardReport["daily"].toArray()) {
        const QJsonObject row = value.toObject();
        if (row["day"].toString() == today) {
            income = row["income"].toInteger();
            seconds = row["seconds"].toInteger();
            break;
        }
    }
    int active = 0;
    int warnings = 0;
    for (const auto &value : m_machines) {
        const QJsonObject machine = value.toObject();
        if (machine["session_id"].isDouble()) ++active;
        if (isLowBalance(machine)) ++warnings;
    }
    rollStat(m_todayIncomeValue, income / 100.0, [](double value) {
        return QStringLiteral("¥ %1").arg(value, 0, 'f', 2);
    });
    rollStat(m_todayDurationValue, double(seconds), [](double value) {
        return MainWindow::duration(qint64(value));
    });
    rollStat(m_onlineValue, active, [](double value) {
        return QStringLiteral("%1 人").arg(qRound(value));
    });
    const double utilization = m_machines.isEmpty() ? 0.0 : active * 100.0 / m_machines.size();
    rollStat(m_utilizationValue, utilization, [](double value) {
        return QStringLiteral("%1%").arg(value, 0, 'f', 0);
    });
    rollStat(m_warningValue, warnings, [](double value) {
        return QStringLiteral("%1 个").arg(qRound(value));
    });
}

void MainWindow::updateMachineCards() {
    QSet<int> validIds;
    for (int row = 0; row < m_machines.size(); ++row) {
        const QJsonObject machine = m_machines[row].toObject();
        const int id = machine["id"].toInt();
        validIds.insert(id);
        MachineCard *card = m_machineCards.value(id, nullptr);
        if (!card) {
            card = new MachineCard();
            m_machineCards[id] = card;
            connect(card, &MachineCard::clicked, this, &MainWindow::selectMachine);
        }
        m_floorPlan->addMachineCard(id, card);
        card->setData(machine, machineUserName(machine), isLowBalance(machine));
        card->setSelected(id == m_selectedMachineId);
    }
    for (auto it = m_machineCards.begin(); it != m_machineCards.end();) {
        if (!validIds.contains(it.key())) {
            m_floorPlan->removeMachineCard(it.key());
            it = m_machineCards.erase(it);
        } else ++it;
    }
    updateMachinePanel();
}

void MainWindow::updateElapsedTimes() {
    for (const auto &value : m_machines) {
        const QJsonObject machine = value.toObject();
        if (MachineCard *card = m_machineCards.value(machine["id"].toInt(), nullptr))
            card->setData(machine, machineUserName(machine), isLowBalance(machine));
    }
    updateMachinePanel();
}

void MainWindow::updateMemberTable() {
    int selectedId = 0;
    if (m_memberTable->currentRow() >= 0 && m_memberTable->item(m_memberTable->currentRow(), 0))
        selectedId = m_memberTable->item(m_memberTable->currentRow(), 0)->data(Qt::UserRole).toInt();
    m_memberTable->blockSignals(true);
    m_memberTable->setRowCount(m_members.size());
    for (int row = 0; row < m_members.size(); ++row) {
        const QJsonObject member = m_members[row].toObject();
        bool active = false;
        bool warning = false;
        for (const auto &value : m_machines) {
            const QJsonObject machine = value.toObject();
            if (machine["session_id"].isDouble() && machine["member_id"].toInt() == member["id"].toInt()) {
                active = true;
                warning = isLowBalance(machine);
                break;
            }
        }
        const QStringList values{QString::number(member["id"].toInt()), member["name"].toString(),
            money(member["balance"].toInteger()), warning ? QStringLiteral("余额预警") : active ? QStringLiteral("上机中") : QStringLiteral("空闲")};
        for (int column = 0; column < values.size(); ++column) {
            auto *item = new QTableWidgetItem(values[column]);
            if (column == 0) item->setData(Qt::UserRole, member["id"].toInt());
            if (warning && (column == 2 || column == 3)) item->setForeground(QColor(QStringLiteral("#FB923C")));
            m_memberTable->setItem(row, column, item);
        }
        if (member["id"].toInt() == selectedId) m_memberTable->selectRow(row);
    }
    m_memberTable->blockSignals(false);
    const QJsonObject member = selectedMember();
    m_selectedMemberLabel->setText(member.isEmpty() ? QStringLiteral("请先在表格中选择会员")
        : QStringLiteral("已选择：%1（余额 %2 元）").arg(member["name"].toString(), money(member["balance"].toInteger())));
    m_rechargeButton->setEnabled(!member.isEmpty());
    const QString filter = m_memberTableSearch->text();
    bool hasVisibleMember = false;
    for (int row = 0; row < m_memberTable->rowCount(); ++row) {
        const QString value = m_memberTable->item(row, 0)->text() + m_memberTable->item(row, 1)->text();
        const bool matches = value.contains(filter, Qt::CaseInsensitive);
        m_memberTable->setRowHidden(row, !matches);
        hasVisibleMember = hasVisibleMember || matches;
    }
    m_memberTable->setVisible(hasVisibleMember);
    m_memberEmptyState->setVisible(!hasVisibleMember);
}

void MainWindow::updateReport() {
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

QJsonObject MainWindow::selectedMachine() const {
    for (const auto &value : m_machines) {
        const QJsonObject machine = value.toObject();
        if (machine["id"].toInt() == m_selectedMachineId) return machine;
    }
    return {};
}

QJsonObject MainWindow::selectedMember() const {
    if (!m_memberTable || m_memberTable->currentRow() < 0) return {};
    QTableWidgetItem *item = m_memberTable->item(m_memberTable->currentRow(), 0);
    return item ? memberById(item->data(Qt::UserRole).toInt()) : QJsonObject{};
}

QJsonObject MainWindow::memberById(int id) const {
    for (const auto &value : m_members) {
        const QJsonObject member = value.toObject();
        if (member["id"].toInt() == id) return member;
    }
    return {};
}

QString MainWindow::machineUserName(const QJsonObject &machine) const {
    if (!machine["session_id"].isDouble()) return QStringLiteral("—");
    const int memberId = machine["member_id"].toInt();
    if (memberId == 0) return QStringLiteral("散客");
    const QJsonObject member = memberById(memberId);
    return member.isEmpty() ? QStringLiteral("会员 %1").arg(memberId) : member["name"].toString();
}

bool MainWindow::isLowBalance(const QJsonObject &machine) const {
    if (!machine["session_id"].isDouble() || machine["member_id"].toInt() == 0) return false;
    const QJsonObject member = memberById(machine["member_id"].toInt());
    return !member.isEmpty() && member["balance"].toInteger() < machine["fee"].toInteger() + machine["unit_price"].toInteger();
}

void MainWindow::selectMachine(int machineId) {
    m_selectedMachineId = machineId;
    for (auto it = m_machineCards.begin(); it != m_machineCards.end(); ++it)
        it.value()->setSelected(it.key() == machineId);
    updateMemberCombo();
    updateMachinePanel();
}

void MainWindow::updateMemberCombo() {
    if (!m_userCombo) return;
    const QJsonObject machine = selectedMachine();
    const int activeMember = machine["member_id"].toInt();
    int desired = activeMember > 0 ? activeMember : m_userCombo->currentData().toInt();
    const QString filter = m_memberSearch->text().trimmed();
    m_userCombo->blockSignals(true);
    m_userCombo->clear();
    m_userCombo->addItem(QStringLiteral("散客（现金或扫码结算）"), 0);
    int desiredIndex = 0;
    for (const auto &value : m_members) {
        const QJsonObject member = value.toObject();
        const QString id = QString::number(member["id"].toInt());
        const QString name = member["name"].toString();
        if (activeMember <= 0 && !filter.isEmpty() && !name.contains(filter, Qt::CaseInsensitive)
            && !id.contains(filter)) continue;
        const int index = m_userCombo->count();
        m_userCombo->addItem(QStringLiteral("%1 · %2 号 · 余额 %3 元").arg(name, id, money(member["balance"].toInteger())),
            member["id"].toInt());
        if (member["id"].toInt() == desired) desiredIndex = index;
    }
    m_userCombo->setCurrentIndex(desiredIndex);
    m_userCombo->blockSignals(false);
    updateMachinePanel();
}

void MainWindow::updateMachinePanel() {
    if (!m_machineTitle) return;
    const QJsonObject machine = selectedMachine();
    const bool selected = !machine.isEmpty();
    const bool active = machine["session_id"].isDouble();
    const bool warning = isLowBalance(machine);
    const int memberId = active ? machine["member_id"].toInt() : m_userCombo->currentData().toInt();
    m_machineTitle->setText(selected ? QStringLiteral("%1 号机").arg(machine["id"].toInt()) : QStringLiteral("请选择机位"));
    m_machineStatus->setText(!selected ? QStringLiteral("—") : warning ? QStringLiteral("余额不足")
        : active ? QStringLiteral("计费中") : QStringLiteral("空闲"));
    m_machineStatus->setProperty("status", warning ? "warning" : active ? "active" : "idle");
    m_machineStatus->style()->unpolish(m_machineStatus);
    m_machineStatus->style()->polish(m_machineStatus);
    m_machineArea->setText(selected ? machine["area"].toString() : QStringLiteral("—"));
    QString areaImagePath;
    if (selected) {
        const QString area = machine["area"].toString();
        if (area == QStringLiteral("大厅·标准区")) areaImagePath = QStringLiteral(":/netbar/images/standard_hall.jpg");
        else if (area == QStringLiteral("大厅·电竞区")) areaImagePath = QStringLiteral(":/netbar/images/esports_hall.jpg");
        else if (area == QStringLiteral("包间 A") || area == QStringLiteral("包间A"))
            areaImagePath = QStringLiteral(":/netbar/images/private_a.jpg");
        else if (area == QStringLiteral("包间 B") || area == QStringLiteral("包间B"))
            areaImagePath = QStringLiteral(":/netbar/images/private_b.jpg");
    }
    QPixmap areaImage(areaImagePath);
    if (!areaImage.isNull()) {
        const QPixmap scaled = areaImage.scaled(600, 192, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        areaImage = scaled.copy((scaled.width() - 600) / 2, (scaled.height() - 192) / 2, 600, 192);
    }
    m_machineAreaImage->setPixmap(areaImage);
    m_machineAreaImage->setVisible(!areaImage.isNull());
    // 硬件线稿图标染成青色后以 data URI 内嵌，适配深色面板。
    const QString cpuIcon = tintedIconDataUri(QStringLiteral(":/netbar/images/cpu.png"), QColor(QStringLiteral("#22D3EE")), 36);
    const QString gpuIcon = tintedIconDataUri(QStringLiteral(":/netbar/images/gpu.png"), QColor(QStringLiteral("#22D3EE")), 36);
    const QString memoryIcon = tintedIconDataUri(QStringLiteral(":/netbar/images/memory.png"), QColor(QStringLiteral("#22D3EE")), 36);
    m_machineConfig->setText(selected ? QStringLiteral(
        "<table cellspacing='0' cellpadding='1'>"
        "<tr><td><img src='%1' width='18' height='18'></td><td>%2</td></tr>"
        "<tr><td><img src='%3' width='18' height='18'></td><td>%4</td></tr>"
        "<tr><td><img src='%5' width='18' height='18'></td><td>%6 内存</td></tr></table>")
        .arg(cpuIcon, machine["cpu"].toString().toHtmlEscaped(), gpuIcon, machine["gpu"].toString().toHtmlEscaped(),
             memoryIcon, machine["memory"].toString().toHtmlEscaped()) : QStringLiteral("—"));
    m_machineRate->setText(selected ? QStringLiteral("%1 元/单元").arg(money(machine["unit_price"].toInteger())) : QStringLiteral("—"));
    m_machineUser->setText(active ? machineUserName(machine) : selected ? m_userCombo->currentText() : QStringLiteral("—"));
    m_machineStart->setText(active ? dateTime(machine["start_time"].toInteger()) : QStringLiteral("—"));
    m_machineDuration->setText(active ? duration(QDateTime::currentSecsSinceEpoch() - machine["start_time"].toInteger()) : QStringLiteral("—"));
    m_machineFee->setText(selected ? QStringLiteral("%1 元").arg(money(machine["fee"].isUndefined()
        ? machine["unit_price"].toInteger() : machine["fee"].toInteger())) : QStringLiteral("—"));
    m_startButton->setEnabled(selected && !active);
    m_stopButton->setEnabled(selected && active);
    m_memberSearch->setEnabled(selected && !active);
    m_userCombo->setEnabled(selected && !active);
    m_paymentCombo->setEnabled(selected && memberId == 0);
    m_machineRechargeButton->setEnabled(memberId > 0);
    if (!selected) m_machineHint->setText(QStringLiteral("点击左侧机位卡片开始操作。"));
    else if (active) m_machineHint->setText(QStringLiteral("记录号：%1。%2").arg(machine["session_id"].toInt())
        .arg(memberId > 0 ? QStringLiteral("结算时从会员余额扣款。") : QStringLiteral("请在上方选择现金或扫码模拟支付。")));
    else m_machineHint->setText(QStringLiteral("上机即收取第一个计费单元费用：%1 元，不足一个单元按一个单元计算。")
        .arg(money(machine["unit_price"].toInteger())));
}

void MainWindow::startSession() {
    const QJsonObject machine = selectedMachine();
    if (machine.isEmpty() || machine["session_id"].isDouble()) return;
    const int memberId = m_userCombo->currentData().toInt();
    m_startButton->setEnabled(false);
    const bool sent = send({{"cmd", "start"}, {"machine_id", machine["id"].toInt()}, {"member_id", memberId}},
        [this, machine](const QJsonObject &response) {
            if (!response["ok"].toBool()) { showError(response); updateMachinePanel(); return; }
            notify(QStringLiteral("%1 号机上机成功，记录号 %2").arg(machine["id"].toInt()).arg(response["data"].toInt()),
                QStringLiteral("success"));
            refreshMembers();
            refreshMachines();
            refreshDashboard();
        });
    if (!sent) updateMachinePanel();
}

void MainWindow::stopSession() {
    const QJsonObject machine = selectedMachine();
    if (!machine["session_id"].isDouble()) return;
    const QString method = machine["member_id"].toInt() > 0 ? QStringLiteral("balance") : m_paymentCombo->currentData().toString();
    m_stopButton->setEnabled(false);
    const bool sent = send({{"cmd", "stop"}, {"session_id", machine["session_id"].toInt()}, {"method", method}},
        [this, machine](const QJsonObject &response) {
            if (!response["ok"].toBool()) { showError(response); updateMachinePanel(); return; }
            const qint64 fee = response["data"].toObject()["fee"].toInteger();
            notify(QStringLiteral("%1 号机结算完成，费用 %2 元").arg(machine["id"].toInt()).arg(money(fee)),
                QStringLiteral("success"));
            refreshMembers();
            refreshMachines();
            refreshDashboard();
            refreshReport();
        });
    if (!sent) updateMachinePanel();
}

void MainWindow::addMember() {
    const QString name = m_newMemberName->text().trimmed();
    if (name.isEmpty()) { notify(QStringLiteral("请输入新会员姓名"), QStringLiteral("warning")); return; }
    send({{"cmd", "add_member"}, {"name", name}}, [this](const QJsonObject &response) {
        if (!response["ok"].toBool()) { showError(response); return; }
        m_newMemberName->clear();
        notify(QStringLiteral("会员创建成功，会员号 %1").arg(response["data"].toInt()), QStringLiteral("success"));
        refreshMembers();
    });
}

void MainWindow::rechargeSelectedMember() {
    const QJsonObject member = selectedMember();
    rechargeMember(member["id"].toInt(), qRound64(m_memberRechargeAmount->value() * 100));
}

void MainWindow::rechargeMember(int memberId, qint64 amount) {
    if (memberId <= 0) { notify(QStringLiteral("请先选择需要充值的会员"), QStringLiteral("warning")); return; }
    if (amount <= 0) { notify(QStringLiteral("充值金额必须大于零"), QStringLiteral("warning")); return; }
    send({{"cmd", "recharge"}, {"member_id", memberId}, {"amount", amount}}, [this, amount](const QJsonObject &response) {
        if (!response["ok"].toBool()) { showError(response); return; }
        notify(QStringLiteral("充值成功，到账 %1 元").arg(money(amount)), QStringLiteral("success"));
        refreshMembers();
    });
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

void MainWindow::askAi() {
    if (m_aiRequestActive || (m_aiTypingTimer && m_aiTypingTimer->isActive())) {
        notify(QStringLiteral("AI 正在回答，请稍候"), QStringLiteral("info"));
        return;
    }
    const QString question = m_question->toPlainText().trimmed();
    if (question.isEmpty()) { notify(QStringLiteral("请输入要咨询的问题"), QStringLiteral("warning")); return; }
    m_lastQuestion = question;
    m_question->clear();
    m_chatMessages.append(QJsonObject{{"role", "user"}, {"content", question}, {"state", "done"}});
    m_chatMessages.append(QJsonObject{{"role", "assistant"}, {"content", QStringLiteral("正在结合营业报表分析，请稍候……")}, {"state", "loading"}});
    m_aiRequestActive = true;
    m_aiButton->setEnabled(false);
    m_retryButton->setEnabled(false);
    renderChat();

    const qint64 from = QDateTime(m_fromDate->date(), QTime(0, 0)).toSecsSinceEpoch();
    const qint64 to = QDateTime(m_toDate->date(), QTime(23, 59, 59)).toSecsSinceEpoch();
    QJsonObject request{{"cmd", "ask_ai"}, {"question", question}, {"from", from}, {"to", to},
        {"api_key", m_aiApiKey->text()}, {"base_url", m_aiBaseUrl->text().trimmed()},
        {"model", m_aiModel->text().trimmed()}};
    const bool sent = send(std::move(request),
        [this](const QJsonObject &response) {
            m_aiRequestActive = false;
            int messageIndex = -1;
            for (int i = m_chatMessages.size() - 1; i >= 0; --i) {
                if (m_chatMessages[i]["state"].toString() == QStringLiteral("loading")) {
                    messageIndex = i;
                    break;
                }
            }
            if (!response["ok"].toBool()) {
                if (messageIndex >= 0) {
                    m_chatMessages[messageIndex]["content"] = QStringLiteral("请求失败：%1").arg(response["error"].toString());
                    m_chatMessages[messageIndex]["state"] = QStringLiteral("error");
                }
                const QString error = response["error"].toString();
                if (error.contains(QStringLiteral("密钥"), Qt::CaseInsensitive)
                    || error.contains(QStringLiteral("api"), Qt::CaseInsensitive)
                    || error.contains(QStringLiteral("key"), Qt::CaseInsensitive)) {
                    m_aiSettingsButton->setChecked(true);
                }
                m_aiButton->setEnabled(true);
                m_retryButton->setEnabled(true);
                renderChat();
                refreshStatus();
                return;
            }
            if (messageIndex >= 0) {
                beginAiTyping(response["data"].toObject()["answer"].toString(), messageIndex);
            } else {
                m_aiButton->setEnabled(true);
                renderChat();
                refreshStatus();
            }
        });
    if (!sent) {
        m_aiRequestActive = false;
        m_aiButton->setEnabled(true);
        m_retryButton->setEnabled(true);
        m_chatMessages.last()["content"] = QStringLiteral("请求未发送：服务端未连接。");
        m_chatMessages.last()["state"] = QStringLiteral("error");
        renderChat();
    }
}

void MainWindow::beginAiTyping(const QString &answer, int messageIndex) {
    m_aiTypingTimer->stop();
    m_aiFullAnswer = answer;
    m_aiTypingIndex = 0;
    m_aiTypingMessageIndex = messageIndex;
    m_chatMessages[messageIndex]["content"] = QString();
    m_chatMessages[messageIndex]["state"] = QStringLiteral("typing");
    m_aiButton->setEnabled(false);
    m_retryButton->setEnabled(false);
    m_aiStatusLabel->setText(QStringLiteral("AI 正在逐字输入……"));
    renderChat();
    if (m_aiFullAnswer.isEmpty()) finishAiTyping();
    else m_aiTypingTimer->start();
}

void MainWindow::advanceAiTyping() {
    if (m_aiTypingMessageIndex < 0 || m_aiTypingMessageIndex >= m_chatMessages.size()) {
        finishAiTyping();
        return;
    }
    ++m_aiTypingIndex;
    if (m_aiTypingIndex >= m_aiFullAnswer.size()) {
        finishAiTyping();
        return;
    }
    m_chatMessages[m_aiTypingMessageIndex]["content"] = m_aiFullAnswer.left(m_aiTypingIndex);
    renderChat();
}

void MainWindow::finishAiTyping() {
    m_aiTypingTimer->stop();
    if (m_aiTypingMessageIndex >= 0 && m_aiTypingMessageIndex < m_chatMessages.size()) {
        m_chatMessages[m_aiTypingMessageIndex]["content"] = m_aiFullAnswer;
        m_chatMessages[m_aiTypingMessageIndex]["state"] = QStringLiteral("done");
    }
    m_aiTypingMessageIndex = -1;
    m_aiTypingIndex = 0;
    m_aiFullAnswer.clear();
    m_aiButton->setEnabled(true);
    m_retryButton->setEnabled(false);
    renderChat();
    refreshStatus();
}

void MainWindow::retryAi() {
    if (m_lastQuestion.isEmpty()) return;
    m_question->setPlainText(m_lastQuestion);
    askAi();
}

void MainWindow::renderChat() {
    QString html = QStringLiteral("<html><body style='font-family:sans-serif;font-size:14px;color:#E2E8F0;'>");
    for (const QJsonObject &message : m_chatMessages) {
        const bool user = message["role"].toString() == QStringLiteral("user");
        const bool error = message["state"].toString() == QStringLiteral("error");
        const QString state = message["state"].toString();
        const QString rawContent = message["content"].toString();
        QString content;
        if (!user && !error && (state == QStringLiteral("done") || state == QStringLiteral("typing"))) {
            content = markdownFragment(rawContent);
            if (state == QStringLiteral("typing"))
                content += QStringLiteral("<span style='color:#22D3EE;'>▍</span>");
        } else {
            content = rawContent.toHtmlEscaped();
            content.replace('\n', QStringLiteral("<br>"));
        }
        const QString background = user ? QStringLiteral("#6366F1") : QStringLiteral("#1B2340");
        const QString color = error ? QStringLiteral("#F87171") : user ? QStringLiteral("#FFFFFF") : QStringLiteral("#E2E8F0");
        const QString role = user ? QStringLiteral("我")
            : QStringLiteral("<img src=':/netbar/images/ai_avatar.png' width='24' height='24'> AI 经营助手");
        int bubblePercent = 82;
        if (user) {
            QFont bubbleFont = m_chatBrowser->font();
            bubbleFont.setPixelSize(14);
            const QFontMetrics metrics(bubbleFont);
            int textWidth = 0;
            const QStringList lines = rawContent.split(QLatin1Char('\n'));
            for (const QString &line : lines) textWidth = qMax(textWidth, metrics.horizontalAdvance(line));
            const int viewportWidth = qMax(300, m_chatBrowser->viewport()->width());
            bubblePercent = qBound(8, qCeil((textWidth + 34) * 100.0 / viewportWidth) + 2, 68);
        }
        const int spacerPercent = 100 - bubblePercent;
        if (user) {
            html += QStringLiteral("<table width='100%' cellspacing='0' cellpadding='12'>"
                "<tr><td colspan='2' align='right'><div style='color:#94A3B8;font-size:11px;'>%1</div></td></tr>"
                "<tr><td width='%2%'></td><td width='%3%' bgcolor='%4' style='color:%5;'>%6</td></tr></table>")
                .arg(role).arg(spacerPercent).arg(bubblePercent).arg(background, color, content);
        } else {
            html += QStringLiteral("<table width='100%' cellspacing='0' cellpadding='12'>"
                "<tr><td colspan='2' align='left'><div style='color:#94A3B8;font-size:11px;'>%1</div></td></tr>"
                "<tr><td width='%2%' bgcolor='%3' style='color:%4;'>%5</td><td width='%6%'></td></tr></table>")
                .arg(role).arg(bubblePercent).arg(background, color, content).arg(spacerPercent);
        }
    }
    html += QStringLiteral("</body></html>");
    m_chatBrowser->document()->setDefaultStyleSheet(QStringLiteral(
        "p { margin-top:0px; margin-bottom:8px; }"
        "h1 { color:#F1F5F9; font-size:20px; margin-top:10px; margin-bottom:8px; }"
        "h2 { color:#F1F5F9; font-size:18px; margin-top:10px; margin-bottom:8px; }"
        "h3 { color:#F1F5F9; font-size:16px; margin-top:8px; margin-bottom:6px; }"
        "ul,ol { margin-top:4px; margin-bottom:8px; }"
        "a { color:#22D3EE; text-decoration:none; }"
        "pre { color:#E2E8F0; background-color:#0B1020; font-family:monospace; }"
        "blockquote { color:#CBD5E1; }"));
    m_chatBrowser->setHtml(html);
    m_chatBrowser->verticalScrollBar()->setValue(m_chatBrowser->verticalScrollBar()->maximum());
}

QString MainWindow::money(qint64 fen) {
    return QStringLiteral("%1.%2").arg(fen / 100).arg(fen % 100, 2, 10, QChar('0'));
}

QString MainWindow::duration(qint64 seconds) {
    if (seconds < 0) seconds = 0;
    return QStringLiteral("%1:%2:%3").arg(seconds / 3600, 2, 10, QChar('0'))
        .arg(seconds % 3600 / 60, 2, 10, QChar('0')).arg(seconds % 60, 2, 10, QChar('0'));
}

QString MainWindow::dateTime(qint64 seconds) {
    return QDateTime::fromSecsSinceEpoch(seconds).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}
