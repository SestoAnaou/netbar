#include "mainwindow.h"
#include <QtWidgets>

void MainWindow::buildLogin() {
    m_shell=new QStackedWidget;
    auto *page=new QWidget;
    page->setObjectName("central");
    auto *layout=new QVBoxLayout(page);
    auto *card=new QFrame;
    card->setObjectName("card");
    card->setFixedWidth(440);
    layout->addWidget(card,0,Qt::AlignCenter);
    auto *form=new QVBoxLayout(card);
    form->setContentsMargins(32,32,32,32);
    form->setSpacing(16);
    auto *title=new QLabel("NetBar   /   收银工作台");
    title->setObjectName("pageTitle");
    form->addWidget(title);
    m_loginHint=new QLabel("正在连接本机服务端…");
    m_loginHint->setWordWrap(true);
    m_loginHint->setObjectName("hintLabel");
    form->addWidget(m_loginHint);
    m_role=new QComboBox;
    m_role->addItem("收银员","cashier");
    m_role->addItem("管理员","admin");
    form->addWidget(m_role);
    m_password=new QLineEdit;
    m_cashierPassword=new QLineEdit;
    m_cashierPassword->setPlaceholderText("设置收银员密码");
    m_login=new QPushButton("登录");
    m_login->setEnabled(false);
    m_login->setProperty("primary",true);
    for (auto *box : {m_password,m_cashierPassword}) {
        box->setMaxLength(128);
        box->setEchoMode(QLineEdit::Password);
        form->addWidget(box);
        connect(box,&QLineEdit::returnPressed,m_login,&QPushButton::click);
    }
    m_cashierPassword->hide();
    form->addWidget(m_login);
    m_shell->addWidget(page);
    connect(m_login,&QPushButton::clicked,this,[this] {
        m_login->setEnabled(false);
        m_loginHint->setText("正在验证身份…");
        QJsonObject request{{"cmd",m_setup?"setup":"login"},{"role",m_role->currentData().toString()},
                            {"password",m_password->text()},{"cashier",m_cashierPassword->text()}};
        m_password->clear();
        m_cashierPassword->clear();
        send(request,[this](const QJsonObject &r){
            if (!r["ok"].toBool()) {
                m_loginHint->setText(r["error"].toString());
                m_login->setEnabled(true);
                m_password->setFocus();
                return;
            }
            m_actor=r["data"].toString();
            enterApp();
        });
    });
}

// 只核对已提交的流水，绝不自动重发扣款或入账指令。
void MainWindow::recoverTopups() {
    QSettings store("NetBar","CashDesk");
    store.beginGroup("pending");
    auto keys=store.childKeys();
    m_checkingTopups=!keys.isEmpty();
    for (const auto &key:keys) {
        auto request=QJsonDocument::fromJson(store.value(key).toByteArray()).object();
        request["cmd"]="lookup_recharge";
        send(request,[this,key,request](const QJsonObject &r){
            if (!r["ok"].toBool()) { showError(r); return; }
            QSettings db("NetBar","CashDesk");
            db.beginGroup("pending");
            db.remove(key);
            m_checkingTopups=!db.childKeys().isEmpty();
            QString result=r["data"].isNull() ? "未查到入账，请核对后再操作" : "已经到账，请勿重复充值";
            notify(QString("会员 #%1 · 实充 %2 元 · %3").arg(request["member_id"].toInt())
                   .arg(money(request["amount"].toInteger()),result),"warning");
        });
    }
}
