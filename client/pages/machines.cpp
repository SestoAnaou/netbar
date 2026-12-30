#include "mainwindow.h"
#include "widgets/components.h"
#include "theme.h"
using namespace UiParts;

#include "floorplanwidget.h"
#include "machinecard.h"
#include "pricing.h"
QWidget *MainWindow::createMachinesPage() {
    auto *page = new QWidget(this);
    auto *layout = pageLayout(page);
    auto *top = new QHBoxLayout;
    top->addWidget(pageHeader(QStringLiteral("机位管理"), QStringLiteral("选择机位办理上机、充值或结算"), page), 1);
    auto *zoomOut = new QPushButton(QStringLiteral("缩小"), page);
    auto *zoomIn = new QPushButton(QStringLiteral("放大"), page);
    auto *fit = new QPushButton(QStringLiteral("适应窗口"), page);
    auto *refresh = new QPushButton(QStringLiteral("刷新机位"), page);
    auto *toggle = new QPushButton("网格视图");
    toggle->setCheckable(true);
    top->addWidget(toggle, 0, Qt::AlignTop);
    top->addWidget(zoomOut, 0, Qt::AlignTop);
    top->addWidget(zoomIn, 0, Qt::AlignTop);
    top->addWidget(fit, 0, Qt::AlignTop);
    top->addWidget(refresh, 0, Qt::AlignTop);
    layout->addLayout(top);

    auto *content = new QHBoxLayout;
    content->setSpacing(16);
    m_floorPlan = new FloorPlanWidget(page);
    m_floorPlan->setToolTip(QStringLiteral("灰色：空闲　绿色：计费中　橙色：余额预警"));
    m_machineCounts = new QLabel("正在获取机位状态");
    layout->addWidget(m_machineCounts);
    auto *views = new QStackedWidget;
    views->addWidget(m_floorPlan);
    auto *gridPage = new QWidget;
    auto *grid = new QGridLayout(gridPage);
    grid->setContentsMargins(0,0,0,0);
    grid->setSpacing(12);
    for (int id = 1; id <= 12; ++id) {
        auto *card = new MachineCard;
        card->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        grid->addWidget(card, (id-1)/4, (id-1)%4);
        m_gridCards.insert(id, card);
        connect(card, &MachineCard::clicked, this, &MainWindow::selectMachine);
    }
    views->addWidget(gridPage);
    content->addWidget(views, 1);
    connect(toggle, &QPushButton::toggled, this, [=](bool list) {
        views->setCurrentIndex(list ? 1 : 0);
        toggle->setText(list ? "平面图" : "网格视图");
        for (auto *button : {zoomIn,zoomOut,fit}) button->setVisible(!list);
    });

    auto *panel = new QFrame(page);
    panel->setObjectName(QStringLiteral("sidePanel"));
    panel->setFixedWidth(340);
    auto *panelLayout = new QVBoxLayout(panel);
    panelLayout->setContentsMargins(18, 14, 18, 14);
    panelLayout->setSpacing(6);
    m_machineAreaImage = new QLabel(panel);
    m_machineAreaImage->setObjectName(QStringLiteral("areaImage"));
    m_machineAreaImage->setFixedSize(300, 96);
    m_machineAreaImage->setAlignment(Qt::AlignCenter);
    m_machineAreaImage->setScaledContents(true);
    m_machineAreaImage->hide();
    panelLayout->addWidget(m_machineAreaImage);
    auto *titleRow = new QHBoxLayout;
    m_machineTitle = new QLabel(QStringLiteral("请选择机位"), panel);
    m_machineTitle->setObjectName(QStringLiteral("panelTitle"));
    m_machineStatus = new QLabel(QStringLiteral("—"), panel);
    m_machineStatus->setObjectName(QStringLiteral("cardStatus"));
    titleRow->addWidget(m_machineTitle);
    titleRow->addStretch();
    titleRow->addWidget(m_machineStatus);
    auto *close = new QPushButton("×");
    close->setToolTip("收起机位详情");
    titleRow->addWidget(close);
    panelLayout->addLayout(titleRow);

    auto *details = new QFormLayout;
    details->setObjectName("sessionDetails");
    details->setHorizontalSpacing(12);
    details->setVerticalSpacing(5);
    m_machineArea = new QLabel(QStringLiteral("—"), panel);
    m_machineConfig = new QLabel(QStringLiteral("—"), panel);
    m_machineRate = new QLabel(QStringLiteral("—"), panel);
    m_machineUser = new QLabel(QStringLiteral("—"), panel);
    m_machineUser->setWordWrap(true);
    m_machineStart = new QLabel(QStringLiteral("—"), panel);
    m_machineDuration = new QLabel(QStringLiteral("—"), panel);
    m_machineFee = new QLabel(QStringLiteral("—"), panel);
    for (auto *label : {m_machineArea, m_machineConfig, m_machineRate, m_machineUser, m_machineStart, m_machineDuration, m_machineFee})
        label->setObjectName(QStringLiteral("fieldValue"));
    m_machineConfig->setWordWrap(true);
    m_machineConfig->setTextFormat(Qt::RichText);
    details->addRow(QStringLiteral("所在区域"), m_machineArea);
    auto *specs = new QPushButton("硬件配置  ▾");
    specs->setCheckable(true);
    details->addRow(specs);
    details->addRow(m_machineConfig);
    m_machineConfig->hide();
    connect(specs, &QPushButton::toggled, m_machineConfig, &QLabel::setVisible);
    details->addRow(QStringLiteral("计费单价"), m_machineRate);
    details->addRow(QStringLiteral("当前用户"), m_machineUser);
    details->addRow(QStringLiteral("开始时间"), m_machineStart);
    details->addRow(QStringLiteral("已用时长"), m_machineDuration);
    m_countdown=new QLabel(panel);
    m_countdown->setStyleSheet("color:#82DFBE;font-weight:600");
    details->addRow(m_countdown);
    details->addRow(QStringLiteral("当前费用"), m_machineFee);
    m_machineFee->setStyleSheet("font-size:22px;color:#C1ADFF");
    m_machineDuration->setStyleSheet("font-size:18px");
    panelLayout->addLayout(details);
    panelLayout->addWidget(separator(panel));

    m_memberSearch = new QLineEdit(panel);
    m_memberSearch->setPlaceholderText(QStringLiteral("搜索会员姓名或编号"));
    panelLayout->addWidget(m_memberSearch);
    m_userCombo = new QComboBox(panel);
    panelLayout->addWidget(m_userCombo);
    m_plan=new QComboBox(panel);
    m_plan->addItem("普通计时");
    m_plan->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_expiry=new QComboBox(panel);
    m_expiry->addItems({"到期转普通计时","到期自动下机"});
    panelLayout->addWidget(m_plan);
    panelLayout->addWidget(m_expiry);
    connect(m_plan,&QComboBox::currentIndexChanged,this,&MainWindow::updateMachinePanel);
    connect(m_expiry,&QComboBox::currentIndexChanged,this,&MainWindow::updateMachinePanel);
    m_paymentCombo = new QComboBox(panel);
    m_paymentCombo->addItem(QStringLiteral("散客现金支付"), QStringLiteral("cash"));
    m_paymentCombo->addItem(QStringLiteral("散客扫码支付"), QStringLiteral("qrcode"));
    panelLayout->addWidget(m_paymentCombo);
    auto *actions = new QHBoxLayout;
    m_startButton = new QPushButton(QStringLiteral("上机登记"), panel);
    m_startButton->setProperty("primary", true);
    m_stopButton = new QPushButton(QStringLiteral("下机结算"), panel);
    m_stopButton->setProperty("danger", true);
    actions->addWidget(m_startButton);
    actions->addWidget(m_stopButton);
    panelLayout->addLayout(actions);
    m_machineHint = new QLabel(QStringLiteral("空闲机位上机即收取第一个计费单元的费用。"), panel);
    m_machineHint->setObjectName(QStringLiteral("hintLabel"));
    m_machineHint->setWordWrap(true);
    panelLayout->addWidget(m_machineHint);
    panelLayout->addWidget(separator(panel));

    auto *rechargeTitle = new QLabel(QStringLiteral("会员快捷充值"), panel);
    rechargeTitle->setObjectName(QStringLiteral("fieldValue"));
    panelLayout->addWidget(rechargeTitle);
    rechargeTitle->setObjectName("rechargeTitle");
    auto *rechargeRow = new QHBoxLayout;
    m_machineRechargeAmount = new QDoubleSpinBox(panel);
    m_machineRechargeAmount->setRange(0.01, 10000.0);
    m_machineRechargeAmount->setDecimals(2);
    m_machineRechargeAmount->setValue(100.0);
    m_machineRechargeAmount->setPrefix(QStringLiteral("¥ "));
    m_machineRechargeButton = new QPushButton(QStringLiteral("充值"), panel);
    rechargeRow->addWidget(m_machineRechargeAmount);
    rechargeRow->addWidget(m_machineRechargeButton);
    panelLayout->addLayout(rechargeRow);
    panelLayout->addStretch();
    auto *drawer = new QScrollArea;
    drawer->setWidget(panel);
    drawer->setWidgetResizable(true);
    drawer->setFixedWidth(354);
    drawer->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_drawer = drawer;
    content->addWidget(drawer);
    drawer->hide();
    connect(close, &QPushButton::clicked, drawer, &QWidget::hide);
    layout->addLayout(content, 1);

    connect(zoomIn, &QPushButton::clicked, m_floorPlan, &FloorPlanWidget::zoomIn);
    connect(zoomOut, &QPushButton::clicked, m_floorPlan, &FloorPlanWidget::zoomOut);
    connect(fit, &QPushButton::clicked, m_floorPlan, &FloorPlanWidget::resetZoom);
    connect(refresh, &QPushButton::clicked, this, [this] { refreshMembers(); refreshMachines(); });
    connect(m_startButton, &QPushButton::clicked, this, &MainWindow::startSession);
    connect(m_stopButton, &QPushButton::clicked, this, &MainWindow::stopSession);
    connect(m_memberSearch, &QLineEdit::textChanged, this, &MainWindow::updateMemberCombo);
    connect(m_userCombo, &QComboBox::currentIndexChanged, this, &MainWindow::updateMachinePanel);
    connect(m_machineRechargeButton, &QPushButton::clicked, this, [this] {
        const QJsonObject machine = selectedMachine();
        const int activeMember = machine["member_id"].toInt();
        const int memberId = machine["session_id"].isDouble() ? activeMember : m_userCombo->currentData().toInt();
        rechargeMember(memberId, qRound64(m_machineRechargeAmount->value() * 100));
    });
    updateMemberCombo();
    updateMachinePanel();
    return page;
}

void MainWindow::refreshMachines() {
    send({{"cmd", "machines"}}, [this](const QJsonObject &response) {
        if (!response["ok"].toBool()) { showError(response); return; }
        const auto machines = response["data"].toArray();
        if (machines == m_machines) return;
        const auto old = selectedMachine();
        m_machines = machines;
        if (old["session_id"] != selectedMachine()["session_id"]) {
            m_plan->setCurrentIndex(0);
            m_expiry->setCurrentIndex(0);
            m_userCombo->setCurrentIndex(0);
            m_memberSearch->clear();
            updateMemberCombo();
        }
        updateMemberTable();
        updateMachineCards();
        updateDashboardStats();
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
        card->setData(machine, machineUserName(machine), isLowBalance(machine), serverNow());
        card->setSelected(id == m_selectedMachineId);
        if (auto *grid = m_gridCards.value(id)) {
            grid->setData(machine, machineUserName(machine), isLowBalance(machine), serverNow());
            grid->setSelected(id == m_selectedMachineId);
        }
    }
    for (auto it = m_machineCards.begin(); it != m_machineCards.end();) {
        if (!validIds.contains(it.key())) {
            m_floorPlan->removeMachineCard(it.key());
            it = m_machineCards.erase(it);
        } else ++it;
    }
    updateMachinePanel();
}

qint64 MainWindow::serverNow() const { return QDateTime::currentSecsSinceEpoch()+m_timeOffset; }

void MainWindow::updateElapsedTimes() {
    bool due=false;
    for (const auto &value : m_machines) {
        const QJsonObject machine = value.toObject();
        if (machine["next_charge"].toInteger()>0 && machine["next_charge"].toInteger()<=serverNow()) due=true;
        if (auto *grid = m_gridCards.value(machine["id"].toInt()))
            grid->setData(machine, machineUserName(machine), isLowBalance(machine), serverNow());
        if (MachineCard *card = m_machineCards.value(machine["id"].toInt(), nullptr))
            card->setData(machine, machineUserName(machine), isLowBalance(machine), serverNow());
    }
    auto m = selectedMachine();
    if (m_drawer->isVisible() && m_plan->currentIndex()>0 && serverNow()%60==0) updateMachinePanel();
    if (due) refreshMachines();
    if (auto *card=m_machineCards.value(m_selectedMachineId)) m_countdown->setText(card->countdown());
    if (m["session_id"].isDouble())
        m_machineDuration->setText(duration(serverNow()-m["start_time"].toInteger()));
}

QJsonObject MainWindow::selectedMachine() const {
    for (const auto &value : m_machines) {
        const QJsonObject machine = value.toObject();
        if (machine["id"].toInt() == m_selectedMachineId) return machine;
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
    if (!machine["session_id"].isDouble() || machine["member_id"].toInt() == 0 || !machine["expiry_method"].toString().isEmpty()) return false;
    const QJsonObject member = memberById(machine["member_id"].toInt());
    return !member.isEmpty() && member["balance"].toInteger() < machine["fee"].toInteger() + machine["rate"].toInteger(machine["unit_price"].toInteger());
}

void MainWindow::openMachine(int id) {
    m_navigation->setCurrentRow(1);
    selectMachine(id);
}

void MainWindow::selectMachine(int machineId) {
    if (machineId<=0) return;
    qobject_cast<QScrollArea *>(m_drawer)->verticalScrollBar()->setValue(0);
    m_drawer->show();
    if (machineId != m_selectedMachineId) { m_memberSearch->clear(); m_userCombo->setCurrentIndex(0); }
    for (auto *card : m_gridCards) card->setSelected(card->machineId()==machineId);
    if (machineId!=m_selectedMachineId) m_expiry->setCurrentIndex(0);
    m_selectedMachineId = machineId;
    updatePlans();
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
    m_machineAreaImage->setVisible(active && !areaImage.isNull());
    auto *details=m_drawer->findChild<QFormLayout *>("sessionDetails");
    details->setRowVisible(m_machineStart,active);
    details->setRowVisible(m_machineDuration,active);
    details->setRowVisible(m_countdown,active);
    if (auto *card=m_machineCards.value(m_selectedMachineId)) m_countdown->setText(card->countdown());
    // 硬件线稿图标染成青色后以 data URI 内嵌，适配深色面板。
    const QString cpuIcon = tintedIconDataUri(QStringLiteral(":/netbar/images/cpu.png"), QColor(QStringLiteral("#AD93FF")), 36);
    const QString gpuIcon = tintedIconDataUri(QStringLiteral(":/netbar/images/gpu.png"), QColor(QStringLiteral("#AD93FF")), 36);
    const QString memoryIcon = tintedIconDataUri(QStringLiteral(":/netbar/images/memory.png"), QColor(QStringLiteral("#AD93FF")), 36);
    m_machineConfig->setText(selected ? QStringLiteral(
        "<table cellspacing='0' cellpadding='1'>"
        "<tr><td><img src='%1' width='18' height='18'></td><td>%2</td></tr>"
        "<tr><td><img src='%3' width='18' height='18'></td><td>%4</td></tr>"
        "<tr><td><img src='%5' width='18' height='18'></td><td>%6 内存</td></tr></table>")
        .arg(cpuIcon, machine["cpu"].toString().toHtmlEscaped(), gpuIcon, machine["gpu"].toString().toHtmlEscaped(),
             memoryIcon, machine["memory"].toString().toHtmlEscaped()) : QStringLiteral("—"));
    const auto member=memberById(memberId);
    const auto rate=active ? machine["rate"].toInteger(machine["unit_price"].toInteger()) :
        Pricing::rate(machine["unit_price"].toInteger(),member["percent"].toInt(100));
    const auto plan=m_plan->currentData().toJsonObject();
    const bool package=!plan.isEmpty() && !active;
    const auto deadline=active ? machine["expires"].toInteger() : Pricing::deadline(plan,QDateTime::fromSecsSinceEpoch(serverNow()));
    const auto initial=package ? plan[Pricing::priceKey(machine["id"].toInt())].toInteger() : rate;
    m_plan->setVisible(!active);
    m_expiry->setVisible(package);
    const int unit=machine["locked_unit"].toInt(m_rules["unit"].toInt(900));
    const QString interval=unit%60 ? QString::number(unit)+" 秒" : QString::number(unit/60)+" 分钟";
    m_machineRate->setText(selected ? money(rate)+" 元 / "+interval : "—");
    const QString user = active ? machineUserName(machine) : (memberId ? memberById(memberId)["name"].toString() : "散客");
    m_machineUser->setTextFormat(Qt::PlainText);
    m_machineUser->setText(memberId ? user + " · ¥ " + money(memberById(memberId)["balance"].toInteger()) : user);
    m_machineStart->setText(active ? dateTime(machine["start_time"].toInteger()) : QStringLiteral("—"));
    m_machineDuration->setText(active ? duration(serverNow() - machine["start_time"].toInteger()) : QStringLiteral("—"));
    m_machineFee->setText(selected ? QStringLiteral("%1 元").arg(money(!active
        ? initial : machine["fee"].toInteger())) : QStringLiteral("—"));
    m_startButton->setVisible(!active);
    m_stopButton->setVisible(active);
    m_memberSearch->setVisible(!active);
    m_userCombo->setVisible(!active);
    m_paymentCombo->setVisible(!memberId && (active || (package && m_expiry->currentIndex()==1)));
    m_startButton->setEnabled(selected && !active && (!package || deadline>0) && !m_rules.isEmpty());
    m_stopButton->setEnabled(selected && active);
    m_memberSearch->setEnabled(selected && !active);
    m_userCombo->setEnabled(selected && !active);
    m_paymentCombo->setEnabled(selected && memberId == 0);
    m_machineRechargeButton->setEnabled(memberId > 0);
    m_machineRechargeAmount->setVisible(memberId > 0);
    m_machineRechargeButton->setVisible(memberId > 0);
    m_drawer->findChild<QLabel *>("rechargeTitle")->setVisible(memberId > 0);
    if (!selected) m_machineHint->setText(QStringLiteral("点击左侧机位卡片开始操作。"));
    else if (package || (active && !machine["plan"].toString().isEmpty())) {
        const QString title=active ? machine["plan"].toString() : plan["name"].toString();
        const bool stop=active ? !machine["expiry_method"].toString().isEmpty() : m_expiry->currentIndex()==1;
        QString text;
        if (!deadline) text="当前不在该套餐开放时段，请选择其他套餐";
        else if (active && deadline<=serverNow()) text=title+"已结束，已转普通计时";
        else text=title+" · "+QDateTime::fromSecsSinceEpoch(deadline).toString("MM-dd HH:mm")+" 到期"
            +(stop ? "自动下机" : "转普通计时")+"。套餐不叠加会员折扣，提前下机按全价结算。";
        m_machineHint->setText(text);
    }
    else if (active) m_machineHint->setText(QStringLiteral("记录号：%1。%2").arg(machine["session_id"].toInt())
        .arg(memberId > 0 ? QStringLiteral("结算时从会员余额扣款。") : QStringLiteral("请在上方选择现金或扫码模拟支付。")));
    else m_machineHint->setText(QStringLiteral("上机即收取第一个计费单元费用：%1 元，不足一个单元按一个单元计算。")
        .arg(money(initial)));
}

void MainWindow::startSession() {
    const QJsonObject machine = selectedMachine();
    if (machine.isEmpty() || machine["session_id"].isDouble()) return;
    const int memberId = m_userCombo->currentData().toInt();
    m_startButton->setEnabled(false);
    const auto plan=m_plan->currentData().toJsonObject();
    const auto rate=Pricing::rate(machine["unit_price"].toInteger(),memberById(memberId)["percent"].toInt(100));
    const bool sent = send({{"cmd", "start"}, {"machine_id", machine["id"].toInt()}, {"member_id", memberId},
                            {"version",m_rules["version"]},{"rate",rate},{"plan",plan["name"].toString()},
                            {"stop_at_end",m_expiry->currentIndex()==1},{"method",m_paymentCombo->currentData().toString()}},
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
    send({{"cmd","preview"},{"session_id",machine["session_id"]}},[this,method](const QJsonObject &res){
        updateMachinePanel();
        if (!res["ok"].toBool()) { showError(res); refreshMachines(); return; }
        showReceipt(res["data"].toObject(),method,true);
    });
}

