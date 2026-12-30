#include "mainwindow.h"
#include "pricing.h"
#include <QtWidgets>

namespace {
QString clockText(int minutes) { return QTime(0,0).addSecs(minutes*60).toString("HH:mm"); }
QString period(const QJsonObject &r) {
    const int minutes=r["minutes"].toInt();
    if (minutes) return minutes%60 ? QString("%1 分钟").arg(minutes) : QString("%1 小时").arg(minutes/60);
    return clockText(r["start"].toInt())+" – "+clockText(r["end"].toInt());
}
}

QWidget *MainWindow::createPricingPage() {
    auto *page=new QWidget;
    auto *layout=new QVBoxLayout(page);
    layout->setContentsMargins(28,24,28,26);
    layout->setSpacing(16);
    auto *title=new QLabel("运营管理");
    title->setObjectName("pageTitle");
    layout->addWidget(title);
    auto *bar=new QHBoxLayout;
    auto *group=new QButtonGroup(page);
    auto *add=new QPushButton("＋  新增规则");
    const QStringList keys{"plans","gifts","levels","rates"}, labels{"上机套餐","充值活动","会员等级","基础费率"};
    for (int i=0;i<keys.size();++i) {
        auto *tab=new QPushButton(labels[i]);
        tab->setCheckable(true);
        tab->setChecked(i==0);
        group->addButton(tab);
        bar->addWidget(tab);
        connect(tab,&QPushButton::clicked,page,[this,add,key=keys[i]] { m_ruleKey=key; add->setVisible(key!="rates"); showRules(); });
    }
    bar->addStretch();
    add->setProperty("primary",true);
    auto *logs=new QPushButton("操作日志");
    bar->addWidget(logs);
    connect(logs,&QPushButton::clicked,this,[this]{ showHistory(true); });
    bar->addWidget(add);
    connect(add,&QPushButton::clicked,this,[this] { editRule(-1); });
    layout->addLayout(bar);
    m_ruleHint=new QLabel;
    m_ruleHint->setObjectName("hintLabel");
    m_ruleHint->setWordWrap(true);
    layout->addWidget(m_ruleHint);
    m_rulesTable=new QTableWidget;
    m_rulesTable->setShowGrid(false);
    m_rulesTable->verticalHeader()->hide();
    m_rulesTable->verticalHeader()->setDefaultSectionSize(58);
    m_rulesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_rulesTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_rulesTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    layout->addWidget(m_rulesTable,1);
    connect(m_rulesTable,&QTableWidget::cellDoubleClicked,this,[this](int row,int){ editRule(row); });
    showRules();
    return page;
}

void MainWindow::showRules() {
    const bool plan=m_ruleKey=="plans", gift=m_ruleKey=="gifts";
    m_ruleHint->setText(plan ? "价格单位为元。包时从上机时刻起算，固定时段到指定时间结束。套餐整笔计费，提前下机不退差额，已上机订单保留原价。"
        : gift ? "按单笔实充金额精确匹配，赠送不计入等级。消费优先扣赠送余额。"
               : "按累计实充自动匹配已达到的最高门槛。实付 95% 即 9.5 折，按计费单元四舍五入至分。套餐不叠加折扣。");
    QStringList headers=plan ? QStringList{"名称","时长 / 时段","标准区","电竞区","包间 A","包间 B"}
        : gift ? QStringList{"实充金额","赠送金额","合计到账"} : QStringList{"会员等级","累计实充门槛","计时实付比例"};
    const bool rate=m_ruleKey=="rates";
    if (rate) {
        headers=QStringList{"机位","区域","每单元价格"};
        m_ruleHint->setText(QString("计费单元为 %1 秒。修改单价仅影响新订单，正在计费的订单与套餐到期后的续费仍按开机时价格计算。").arg(m_rules["unit"].toInt()));
    } else headers<<"状态";
    headers<<"操作";
    m_rulesTable->setRowCount(0);
    m_rulesTable->setColumnCount(headers.size());
    m_rulesTable->setHorizontalHeaderLabels(headers);
    auto rules=m_rules[m_ruleKey].toArray();
    for (int i=0;i<rules.size();++i) {
        auto r=rules[i].toObject();
        bool enabled=r["enabled"].toBool();
        QStringList values;
        if (rate) values<<QString("%1 号机").arg(r["id"].toInt())<<r["area"].toString()<<"¥ "+money(r["unit_price"].toInteger());
        else if (plan) {
            values<<r["name"].toString()<<period(r);
            for (auto k : {"p0","p1","p2","p3"}) values<<money(r[k].toInteger());
        } else if (gift) {
            auto amount=r["amount"].toInteger(), bonus=r["bonus"].toInteger();
            values<<"¥ "+money(amount)<<"¥ "+money(bonus)<<"¥ "+money(amount+bonus);
        } else values<<r["name"].toString()<<"¥ "+money(r["paid"].toInteger())<<QString::number(r["percent"].toInt())+"%";
        if (!rate) values<<(enabled ? "● 已启用" : "○ 已停用");
        m_rulesTable->insertRow(i);
        for (int j=0;j<values.size();++j) {
            auto *item=new QTableWidgetItem(values[j]);
            item->setTextAlignment(Qt::AlignCenter);
            if (!rate && j==values.size()-1) item->setForeground(QColor(enabled ? "#62DFB0" : "#9AA2B2"));
            m_rulesTable->setItem(i,j,item);
        }
        auto *edit=new QPushButton("编辑");
        edit->setStyleSheet("margin:8px;padding:4px");
        connect(edit,&QPushButton::clicked,this,[this,i]{ editRule(i); });
        m_rulesTable->setCellWidget(i,values.size(),edit);
    }
}

void MainWindow::editRule(int row) {
    if (m_rules.isEmpty()) { notify("请先连接新版服务端","warning"); return; }
    auto config=m_rules;
    const QString key=m_ruleKey;
    auto rules=config[key].toArray();
    auto r=row<0 ? QJsonObject{} : rules[row].toObject();
    QDialog dialog(this);
    dialog.setWindowTitle(row<0 ? "新增规则" : "编辑规则");
    dialog.setMinimumWidth(390);
    QFormLayout form(&dialog);
    form.setContentsMargins(22,18,22,18);
    form.setSpacing(9);
    form.setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    QLineEdit name(r["name"].toString());
    name.setMaxLength(key=="plans" ? 20 : 12);
    if (key=="plans" || key=="levels") form.addRow("名称",&name);
    QMap<QString,QDoubleSpinBox*> prices;
    auto currency=[&](QString field,QString label) {
        auto *box=new QDoubleSpinBox;
        box->setRange(field=="paid" ? 0 : 0.01,field=="paid" ? 1000000 : 10000);
        box->setValue(r[field].toDouble()/100);
        box->setPrefix("¥ ");
        form.addRow(label,box);
        prices.insert(field,box);
    };
    QComboBox kind;
    QSpinBox length,percent;
    QTimeEdit start,end;
    if (key=="plans") {
        kind.addItems({"包时","固定时段（可跨夜）"});
        kind.setCurrentIndex(row>=0 && !r["minutes"].toInt());
        form.addRow("套餐类型",&kind);
        length.setRange(1,10080);
        length.setValue(r["minutes"].toInt(180));
        length.setSuffix(" 分钟");
        form.addRow("持续时间",&length);
        start.setDisplayFormat("HH:mm");
        end.setDisplayFormat("HH:mm");
        start.setTime(QTime(0,0).addSecs(r["start"].toInt(1320)*60));
        end.setTime(QTime(0,0).addSecs(r["end"].toInt(480)*60));
        form.addRow("开始时间",&start);
        form.addRow("结束时间",&end);
        auto switchType=[&] {
            form.setRowVisible(&length,kind.currentIndex()==0);
            form.setRowVisible(&start,kind.currentIndex()==1);
            form.setRowVisible(&end,kind.currentIndex()==1);
        };
        connect(&kind,&QComboBox::currentIndexChanged,&dialog,switchType);
        switchType();
        currency("p0","标准区"); currency("p1","电竞区"); currency("p2","包间 A"); currency("p3","包间 B");
    } else if (key=="rates") {
        currency("unit_price",QString("%1 号机单价").arg(r["id"].toInt()));
    } else if (key=="gifts") {
        currency("amount","单笔实充"); currency("bonus","赠送金额");
    } else {
        currency("paid","累计实充门槛");
        percent.setRange(1,100);
        percent.setValue(r["percent"].toInt(100));
        percent.setSuffix("%");
        form.addRow("计时实付比例",&percent);
    }
    QCheckBox enabled("启用这条规则");
    enabled.setChecked(r["enabled"].toBool(true));
    if (key!="rates") form.addRow(&enabled);
    QLabel error;
    error.setStyleSheet("color:#FFAC83");
    error.setWordWrap(true);
    form.addRow(&error);
    QPushButton save("保存规则"),cancel("取消");
    save.setProperty("primary",true);
    form.addRow(&cancel,&save);
    connect(&cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    connect(&save,&QPushButton::clicked,&dialog,[&] {
        for (auto it=prices.begin();it!=prices.end();++it) r[it.key()]=qRound64(it.value()->value()*100);
        r["enabled"]=enabled.isChecked();
        if (key=="plans" || key=="levels") r["name"]=name.text().trimmed();
        if (key=="plans") {
            r["minutes"]=kind.currentIndex() ? 0 : length.value();
            r["start"]=start.time().msecsSinceStartOfDay()/60000;
            r["end"]=end.time().msecsSinceStartOfDay()/60000;
        } else if (key=="levels") r["percent"]=percent.value();
        auto updated=rules;
        if (row<0) updated.append(r); else updated[row]=r;
        config[key]=updated;
        error.setText(Pricing::validate(config));
        if (error.text().isEmpty()) dialog.accept();
    });
    if (dialog.exec()==QDialog::Accepted) saveRules(config);
}

void MainWindow::saveRules(const QJsonObject &config) {
    send({{"cmd","save_pricing"},{"rules",config}},[this](const QJsonObject &res){
        if (!res["ok"].toBool()) { showError(res); refreshPricing(); return; }
        notify("规则已保存，正在计费的订单保持原价","success");
    });
}

void MainWindow::refreshPricing() {
    send({{"cmd","pricing"}},[this](const QJsonObject &res) {
        if (!res["ok"].toBool()) { showError(res); return; }
        m_rules=res["data"].toObject();
        showRules();
        int i=0;
        for (auto *button:m_presets) button->hide();
        for (auto v:m_rules["gifts"].toArray()) {
            auto gift=v.toObject();
            if (!gift["enabled"].toBool() || i>=m_presets.size()) continue;
            auto *button=m_presets[i++];
            button->setProperty("amount",gift["amount"].toInteger());
            button->setText(QString("%1 送 %2").arg(gift["amount"].toDouble()/100).arg(gift["bonus"].toDouble()/100));
            button->show();
        }
        updateBonusPreview();
        updatePlans();
        updateMemberCard();
        refreshMachines();
        refreshMembers();
    });
}

void MainWindow::updateBonusPreview() {
    auto amount=qRound64(m_memberRechargeAmount->value()*100);
    const auto gift=Pricing::bonus(m_rules,amount);
    m_bonusPreview->setText("赠送 ¥ "+money(gift)+"    到账 ¥ "+money(amount+gift));
}

void MainWindow::updatePlans() {
    const auto m=selectedMachine();
    const auto id=m["id"].toInt();
    QSignalBlocker block(m_plan);
    QString chosen=m_plan->property("machine").toInt()==id ? m_plan->currentData().toJsonObject()["name"].toString() : QString();
    m_plan->setProperty("machine",id);
    m_plan->clear();
    m_plan->addItem("普通计时");
    for (auto v:m_rules["plans"].toArray()) {
        auto plan=v.toObject();
        if (!plan["enabled"].toBool()) continue;
        const auto text=plan["name"].toString()+"   ¥ "+money(plan[Pricing::priceKey(id)].toInteger())
            + (plan["minutes"].toInt() ? "" : "   "+period(plan));
        m_plan->addItem(text,plan);
        if (plan["name"].toString()==chosen) m_plan->setCurrentIndex(m_plan->count()-1);
    }
    updateMachinePanel();
}
