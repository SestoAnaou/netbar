#include "mainwindow.h"
#include <QtWidgets>

void MainWindow::connectToServer() {
    if (m_socket.state() == QAbstractSocket::UnconnectedState) {
        m_connectionLabel->setText(QStringLiteral("● 服务端连接中"));
        m_connectionLabel->setProperty("state", "connecting");
        m_socket.connectToHost(QHostAddress::LocalHost, 9000);
    }
}

void MainWindow::onConnected() {
    send({{"cmd","hello"}},[this](const QJsonObject &r) {
        if (!r["ok"].toBool()) { m_loginHint->setText("请使用新版服务端"); return; }
        m_setup=r["data"].toObject()["setup"].toBool();
        m_cashierPassword->setVisible(m_setup);
        m_role->setVisible(!m_setup);
        m_password->setPlaceholderText(m_setup ? "设置管理员密码" : "输入密码");
        m_loginHint->setText(m_setup ? "首次使用，请为两个角色设置不同的密码（至少 8 位）" : "请选择工作身份并登录");
        m_login->setText(m_setup ? "初始化并登录" : "登录");
        m_login->setEnabled(true);
        m_password->setFocus();
    });
}

void MainWindow::enterApp() {
    m_navigation->item(5)->setHidden(m_actor!="admin");
    m_logout->setText(m_actor=="admin" ? "管理员 · 退出" : "收银员 · 退出");
    m_shell->setCurrentIndex(1);
    m_clockTimer->start();
    recoverTopups();
    m_connectionLabel->setText(QStringLiteral("● 服务端已连接"));
    m_connectionLabel->setProperty("state", "online");
    m_connectionLabel->style()->unpolish(m_connectionLabel);
    m_connectionLabel->style()->polish(m_connectionLabel);
    m_staleLabel->hide();
    refreshPricing();
    m_refreshTimer->start();
    m_dashboardTimer->start();
    refreshStatus();
    refreshMembers();
    refreshMachines();
    refreshDashboard();
    refreshReport();
}

void MainWindow::onDisconnected() {
    m_actor.clear();
    m_machines={}; m_members={}; m_rules={}; m_selectedMachineId=0;
    m_shell->setCurrentIndex(0);
    m_loginHint->setText("正在重新连接服务端…");
    m_login->setEnabled(false);
    for (auto *dialog:findChildren<QDialog *>()) if (dialog->isVisible()) dialog->reject();
    m_password->clear();
    m_cashierPassword->clear();
    m_aiApiKey->clear();
    m_aiBaseUrl->clear();
    m_aiModel->clear();
    m_aiTypingTimer->stop();
    m_aiRequestActive=false;
    m_aiButton->setEnabled(true);
    m_retryButton->setEnabled(false);
    m_lastQuestion.clear();
    m_chatMessages.clear();
    m_aiFullAnswer.clear();
    m_memberTableSearch->clear();
    m_memberSearch->clear();
    m_userCombo->setCurrentIndex(0);
    m_newMemberName->clear();
    m_chatBrowser->clear();
    m_question->clear();
    m_chatBrowser->hide();
    m_welcome->show();
    m_drawer->hide();
    m_navigation->setCurrentRow(0);
    m_noticeLabel->hide();
    m_startButton->setEnabled(false);
    m_stopButton->setEnabled(false);
    m_clockTimer->stop();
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

}

bool MainWindow::send(QJsonObject req, Callback callback) {
    if (m_socket.state() != QAbstractSocket::ConnectedState) {
        notify(QStringLiteral("服务端未连接，请稍后重试"), QStringLiteral("warning"));
        return false;
    }
    return m_socket.request(std::move(req),std::move(callback));
}

void MainWindow::handleEvent(const QJsonObject &response) {
    const QString event = response["event"].toString();
    if (event=="pricing_changed") {
        refreshPricing();
    } else if (event=="plan_warning") {
        notify(QString("%1 号机套餐将在 15 分钟内结束，请核对到期方式").arg(response["machine_id"].toInt()),"warning");
    } else if (event == QStringLiteral("low_balance")) {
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
}

void MainWindow::refreshStatus() {
    send({{"cmd", "status"}}, [this](const QJsonObject &response) {
        if (!response["ok"].toBool()) return;
        m_timeOffset=response["data"].toObject()["server_time"].toInteger()-QDateTime::currentSecsSinceEpoch();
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

