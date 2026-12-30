#include "mainwindow.h"
#include "widgets/components.h"
#include "theme.h"
using namespace UiParts;

#include "pricing.h"
QWidget *MainWindow::createMembersPage() {
    auto *page = new QWidget(this);
    auto *layout = pageLayout(page);
    layout->addWidget(pageHeader(QStringLiteral("会员管理"), QStringLiteral("开户、查询余额并为会员充值"), page));

    auto *controls = new QFrame(page);
    controls->setObjectName(QStringLiteral("card"));
    auto *controlLayout = new QHBoxLayout(controls);
    controlLayout->setContentsMargins(20, 14, 20, 14);
    m_memberTableSearch = new QLineEdit(controls);
    m_memberTableSearch->setPlaceholderText(QStringLiteral("搜索会员姓名或编号"));
    m_memberTableSearch->setClearButtonEnabled(true);
    m_newMemberName = new QLineEdit(controls);
    m_newMemberName->setPlaceholderText(QStringLiteral("输入新会员姓名"));
    m_newMemberName->setMaximumWidth(240);
    auto *addButton = new QPushButton(QStringLiteral("新增会员"), controls);
    addButton->setProperty("primary", true);
    auto *refresh = new QPushButton(QStringLiteral("刷新"), controls);
    controlLayout->addWidget(m_memberTableSearch, 1);
    auto *dialog = new QDialog(page);
    dialog->setWindowTitle("新增会员");
    auto *form = new QVBoxLayout(dialog);
    form->addWidget(new QLabel("会员姓名"));
    form->addWidget(m_newMemberName);
    auto *save = new QPushButton("创建会员");
    save->setEnabled(false);
    connect(m_newMemberName, &QLineEdit::textChanged, save, [save](const QString &value) { save->setEnabled(!value.trimmed().isEmpty()); });
    save->setProperty("primary", true);
    form->addWidget(save);
    connect(save, &QPushButton::clicked, this, &MainWindow::addMember);
    connect(addButton, &QPushButton::clicked, dialog, [=] { dialog->open(); m_newMemberName->setFocus(); });
    controlLayout->addWidget(addButton);
    controlLayout->addWidget(refresh);
    layout->addWidget(controls);

    auto *stats = new QHBoxLayout;
    stats->addWidget(createStatCard("会员总数", &m_memberStats[0], ""));
    stats->addWidget(createStatCard("会员总余额", &m_memberStats[1], "hero"));
    stats->addWidget(createStatCard("今日充值", &m_memberStats[2], ""));
    layout->insertLayout(1, stats);
    auto *body = new QHBoxLayout;
    layout->addLayout(body, 1);
    m_memberTable = new QTableWidget(page);
    m_memberTable->setShowGrid(false);
    m_memberTable->verticalHeader()->setDefaultSectionSize(48);
    m_memberTable->setIconSize(QSize(28,28));
    m_memberTable->setColumnCount(4);
    m_memberTable->setHorizontalHeaderLabels({QStringLiteral("会员号"), QStringLiteral("姓名"),
        QStringLiteral("余额（元）"), QStringLiteral("当前状态")});
    m_memberTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_memberTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_memberTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_memberTable->setAlternatingRowColors(true);
    m_memberTable->verticalHeader()->hide();
    m_memberTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_memberEmptyState = createEmptyState(QStringLiteral(":/netbar/images/empty_member.png"),
        QStringLiteral("暂无匹配会员"), QStringLiteral("更换搜索词或新增会员"), page);
    m_memberEmptyState->hide();
    body->addWidget(m_memberEmptyState, 1);
    body->addWidget(m_memberTable, 1);

    auto *recharge = new QFrame(page);
    recharge->setObjectName(QStringLiteral("card"));
    auto *rechargeLayout = new QVBoxLayout(recharge);
    rechargeLayout->setContentsMargins(16, 10, 16, 10);
    rechargeLayout->setSpacing(4);
    m_selectedMemberLabel = new QLabel(QStringLiteral("请先在表格中选择会员"), recharge);
    m_memberRechargeAmount = new QDoubleSpinBox(recharge);
    m_memberRechargeAmount->setRange(0.01, 10000.0);
    m_memberRechargeAmount->setDecimals(2);
    m_memberRechargeAmount->setValue(100.0);
    m_memberRechargeAmount->setPrefix(QStringLiteral("¥ "));
    m_rechargeButton = new QPushButton(QStringLiteral("确认充值"), recharge);
    m_rechargeButton->setProperty("primary", true);
    m_rechargeButton->setEnabled(false);
    recharge->setFixedWidth(298);
    m_selectedMemberLabel->setObjectName("memberPass");
    m_selectedMemberLabel->setTextFormat(Qt::PlainText);
    m_selectedMemberLabel->setWordWrap(true);
    m_selectedMemberLabel->setMinimumHeight(142);
    rechargeLayout->addWidget(m_selectedMemberLabel);
    auto *presets = new QGridLayout;
    presets->setSpacing(4);
    for (int i=0; i<6; ++i) {
        auto *button=new QPushButton;
        button->setStyleSheet("padding:5px 2px;font-size:12px;");
        presets->addWidget(button,i/2,i%2);
        m_presets.append(button);
        button->hide();
        connect(button,&QPushButton::clicked,this,[this,button] {
            m_memberRechargeAmount->setValue(button->property("amount").toDouble()/100);
        });
    }
    rechargeLayout->addLayout(presets);
    m_memberRechargeAmount->setAccessibleName("充值金额");
    rechargeLayout->addWidget(m_memberRechargeAmount);
    m_bonusPreview=new QLabel;
    m_bonusPreview->setStyleSheet("color:#74E0B5;font-size:13px");
    rechargeLayout->addWidget(m_bonusPreview);
    connect(m_memberRechargeAmount,&QDoubleSpinBox::valueChanged,this,&MainWindow::updateBonusPreview);
    rechargeLayout->addWidget(m_rechargeButton);
    rechargeLayout->addStretch();
    body->addWidget(recharge);

    connect(refresh, &QPushButton::clicked, this, &MainWindow::refreshMembers);
    connect(m_rechargeButton, &QPushButton::clicked, this, &MainWindow::rechargeSelectedMember);
    connect(m_memberTable, &QTableWidget::itemSelectionChanged, this, &MainWindow::updateMemberCard);
    connect(m_memberTableSearch, &QLineEdit::textChanged, this, &MainWindow::updateMemberTable);
    return page;
}

void MainWindow::refreshMembers() {
    send({{"cmd", "members"}}, [this](const QJsonObject &response) {
        if (!response["ok"].toBool()) { showError(response); return; }
        const auto members = response["data"].toArray();
        if (members == m_members && !members.isEmpty()) return;
        m_members = members;
        updateMemberTable();
        updateMemberCombo();
        updateMachineCards();
        updateDashboardStats();
    });
}

void MainWindow::updateMemberTable() {
    m_memberStats[0]->setText(QString::number(m_members.size()));
    qint64 balance = 0;
    for (const auto &v : m_members) balance += v.toObject()["balance"].toInteger();
    m_memberStats[1]->setText("¥ " + money(balance));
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
            if (column == 1) {
                QPixmap avatar(56,56);
                avatar.fill(Qt::transparent);
                QPainter painter(&avatar);
                painter.setRenderHint(QPainter::Antialiasing);
                painter.setBrush(QColor::fromHsv((row%12)*30,105,140));
                painter.setPen(Qt::NoPen);
                painter.drawEllipse(0,0,56,56);
                painter.setPen(Qt::white);
                painter.setFont(QFont("PingFang SC",24));
                painter.drawText(avatar.rect(), Qt::AlignCenter, values[1].left(1));
                painter.end();
                item->setIcon(QIcon(avatar));
            }
            if (column==3 && active) item->setForeground(QColor("#58DBA8"));
            if (warning && (column == 2 || column == 3)) item->setForeground(QColor(QStringLiteral("#FB923C")));
            m_memberTable->setItem(row, column, item);
        }
        if (member["id"].toInt() == selectedId) m_memberTable->selectRow(row);
    }
    m_memberTable->blockSignals(false);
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
    if (m_memberTable->currentRow() >= 0 && m_memberTable->isRowHidden(m_memberTable->currentRow()))
        m_memberTable->setCurrentCell(-1,-1);
    updateMemberCard();
}

void MainWindow::updateMemberCard() {
    auto member = selectedMember();
    QString card="NetBar   /   会员卡\n\n请选择会员";
    if (!member.isEmpty()) {
        auto paid=member["paid"].toInteger();
        qint64 next=0;
        QString nextName;
        for (auto v:m_rules["levels"].toArray()) {
            auto tier=v.toObject();
            auto threshold=tier["paid"].toInteger();
            if (tier["enabled"].toBool() && threshold>paid && (!next || threshold<next)) {
                next=threshold;
                nextName=tier["name"].toString();
            }
        }
        card=QString("%1  ·  %2会员  %3%\n余额 ¥ %4\n本金 %5   赠送 %6\n实充 %7   消费 %8")
            .arg(member["name"].toString(),member["level"].toString(),QString::number(member["percent"].toInt()),
                 money(member["balance"].toInteger()),money(member["principal"].toInteger()),
                 money(member["bonus"].toInteger()),money(paid),money(member["spent"].toInteger()));
        if (next) card+="\n再充 "+money(next-paid)+" 元升级"+nextName;
    }
    m_selectedMemberLabel->setText(card);
    m_rechargeButton->setEnabled(!member.isEmpty());
}

QJsonObject MainWindow::selectedMember() const {
    if (!m_memberTable || m_memberTable->currentRow() < 0 || m_memberTable->isRowHidden(m_memberTable->currentRow())) return {};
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

void MainWindow::addMember() {
    const QString name = m_newMemberName->text().trimmed();
    if (name.isEmpty()) { notify(QStringLiteral("请输入新会员姓名"), QStringLiteral("warning")); return; }
    send({{"cmd", "add_member"}, {"name", name}}, [this](const QJsonObject &response) {
        if (!response["ok"].toBool()) { showError(response); return; }
        m_newMemberName->window()->close();
        m_newMemberName->clear();
        m_memberTableSearch->clear();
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
    if (m_checkingTopups) { notify("正在核对充值结果，请稍候"); return; }
    auto bonus=Pricing::bonus(m_rules,amount);
    auto version=m_rules["version"];
    QMessageBox confirm(QMessageBox::Question,"确认充值",
        QString("%1（会员 #%2）\n实收 ¥ %3，赠送 ¥ %4，合计到账 ¥ %5")
        .arg(memberById(memberId)["name"].toString(),QString::number(memberId),money(amount),money(bonus),money(amount+bonus)),
        QMessageBox::Ok | QMessageBox::Cancel,this);
    confirm.setTextFormat(Qt::PlainText);
    confirm.setDefaultButton(QMessageBox::Cancel);
    if (confirm.exec()!=QMessageBox::Ok) return;
    const QString txn=QUuid::createUuid().toString(QUuid::WithoutBraces);
    QSettings store("NetBar","CashDesk");
    QJsonObject req{{"cmd","recharge"},{"member_id",memberId},{"amount",amount},{"version",version},{"txn",txn}};
    store.setValue("pending/"+txn,QJsonDocument(req).toJson(QJsonDocument::Compact));
    store.sync();
    if (store.status()!=QSettings::NoError) { notify("无法保存本地流水号，已取消充值","error"); return; }
    m_checkingTopups=true;
    send(req, [this,txn](const QJsonObject &response) {
        m_checkingTopups=false;
        QSettings("NetBar","CashDesk").remove("pending/"+txn);
        if (!response["ok"].toBool()) { showError(response); return; }
        refreshDashboard();
        refreshMachines();
        notify(QStringLiteral("充值成功，到账 %1 元").arg(money(response["data"].toObject()["credited"].toInteger())), QStringLiteral("success"));
        refreshMembers();
    });
}

