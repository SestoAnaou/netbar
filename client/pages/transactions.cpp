#include "mainwindow.h"
#include <QtWidgets>

namespace {
QString payment(QString method) {
    if (method=="cash") return "现金";
    if (method=="qrcode") return "扫码";
    if (method=="balance") return "会员余额";
    return "充值";
}
QString operatorName(QString role) {
    if (role=="cashier") return "收银员";
    if (role=="admin") return "管理员";
    return role.isEmpty() ? "历史记录" : role;
}
}

void MainWindow::showReceipt(QJsonObject r,const QString &method,bool preview) {
    auto *dialog=new QDialog(preview ? static_cast<QWidget *>(this) : QApplication::activeModalWidget());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowModality(Qt::WindowModal);
    dialog->setWindowTitle(preview ? "确认下机结算" : "网费明细");
    dialog->setMinimumWidth(420);
    auto *layout=new QVBoxLayout(dialog);
    layout->setContentsMargins(22,18,22,18);
    auto *title=new QLabel(QString("%1 号机    ·    订单 #%2").arg(r["machine_id"].toInt()).arg(r["id"].toInt()));
    title->setObjectName("panelTitle");
    layout->addWidget(title);
    auto *grid=new QGridLayout;
    grid->setVerticalSpacing(7);
    layout->addLayout(grid);
    auto field=[&](QString label,QString text) {
        int i=grid->rowCount();
        auto *name=new QLabel(label);
        name->setObjectName("hintLabel");
        auto *value=new QLabel;
        value->setTextFormat(Qt::PlainText);
        value->setWordWrap(true);
        value->setText(text);
        grid->addWidget(name,i,0);
        grid->addWidget(value,i,1,Qt::AlignRight);
    };
    auto yuan=[](qint64 v){return "¥ "+money(v);};
    const auto tier=r["tier"].toString();
    field("用户",r["name"].toString()+(tier.isEmpty()?"":"   ·   "+tier+"会员"));
    field("上机",dateTime(r["start_time"].toInteger()));
    field(preview?"预览时间":"下机",dateTime(r["end_time"].toInteger()));
    field("使用时长",duration(r["end_time"].toInteger()-r["start_time"].toInteger()));
    if (!r["plan"].toString().isEmpty())
        field(r["plan"].toString(),r["plan_fee"].isNull()?"历史套餐":yuan(r["plan_fee"].toInteger()));
    if (r.contains("units")) {
        const int unit=r["unit_sec"].toInt();
        auto interval=unit%60 ? QString("%1 秒").arg(unit) : QString("%1 分钟").arg(unit/60);
        field("计时单元",interval+" × "+QString::number(r["units"].toInteger()));
        field("每单元实价",yuan(r["unit_price"].toInteger()));
        if (r.contains("discount")) {
            field("计时原价",yuan(r["timed"].toInteger()+r["discount"].toInteger()));
            field("会员优惠",yuan(r["discount"].toInteger()));
        }
        field(r["plan"].toString().isEmpty()?"折后计时费":"超时费用",yuan(r["timed"].toInteger()));
    }
    field("支付方式",payment(method));
    const auto fee=r["fee"].toInteger(), bonus=r["bonus"].toInteger();
    if (r["member_id"].toInt()) {
        field("赠送余额抵扣",yuan(bonus));
        field("本金扣除",yuan(fee-bonus));
        if (!r["balance_after"].isNull()) field("结算后余额",yuan(r["balance_after"].toInteger()));
    }
    if (!preview) field("操作员",operatorName(r["actor"].toString()));
    auto *sum=new QLabel("合计    "+yuan(fee));
    sum->setStyleSheet("font-size:22px;font-weight:600;color:#BBA6FF;padding:8px");
    layout->addWidget(sum,0,Qt::AlignRight);
    auto *buttons=new QHBoxLayout;
    layout->addLayout(buttons);
    auto *cancel=new QPushButton(preview?"取消":"关闭");
    buttons->addWidget(cancel);
    connect(cancel,&QPushButton::clicked,dialog,&QDialog::reject);
    if (preview) {
        auto *confirm=new QPushButton("确认结算");
        confirm->setProperty("primary",true);
        buttons->addWidget(confirm);
        connect(confirm,&QPushButton::clicked,dialog,[this,dialog,r,method] {
            dialog->accept();
            send({{"cmd","stop"},{"session_id",r["id"]},{"quote",r["quote"]},{"method",method}},
                [this,r](const QJsonObject &res) {
                    if (res["ok"].toBool()) notify(QString("%1 号机结算完成 · ¥ %2").arg(r["machine_id"].toInt())
                         .arg(money(res["data"].toObject()["fee"].toInteger())),"success");
                    else showError(res);
                    refreshMembers(); refreshMachines(); refreshDashboard(); refreshReport();
                });
        });
    }
    dialog->open();
}

void MainWindow::showHistory(bool logs) {
    auto *dialog=new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(logs?"操作日志":"交易流水");
    dialog->resize(1010,580);
    auto *layout=new QVBoxLayout(dialog);
    auto *filters=new QHBoxLayout;
    layout->addLayout(filters);
    auto *from=new QDateEdit(QDate::currentDate().addDays(-29));
    auto *to=new QDateEdit(QDate::currentDate());
    for (auto *date:{from,to}) {
        date->setCalendarPopup(true);
        date->setDisplayFormat("yyyy-MM-dd");
        filters->addWidget(date);
    }
    auto *search=new QLineEdit;
    search->setPlaceholderText(logs?"操作或详情":"姓名、会员号或充值流水号");
    filters->addWidget(search,1);
    auto *machine=new QComboBox(dialog);
    auto *method=new QComboBox(dialog);
    machine->addItem("全部机位",0);
    for (int i=1;i<=12;++i) machine->addItem(QString("%1 号机").arg(i),i);
    method->addItem("全部交易",QString(""));
    for (QString key:{"cash","balance","qrcode","recharge"}) method->addItem(payment(key),key);
    if (!logs) { filters->addWidget(machine); filters->addWidget(method); }
    else { method->hide(); machine->hide(); }
    auto *query=new QPushButton("查询");
    query->setProperty("primary",true);
    filters->addWidget(query);
    auto *table=new QTableWidget;
    auto headers=logs ? QStringList{"操作时间","操作员","操作","详情"}
                      : QStringList{"交易时间","用户","机位","交易方式","网费 / 实充","抵扣 / 赠送","操作员"};
    table->setColumnCount(headers.size());
    table->setHorizontalHeaderLabels(headers);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
    if (logs) table->horizontalHeader()->setSectionResizeMode(3,QHeaderView::ResizeToContents);
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(42);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setShowGrid(false);
    layout->addWidget(table);
    auto *bar=new QHBoxLayout;
    auto *hint=new QLabel;
    auto *prev=new QPushButton("上一页"), *next=new QPushButton("下一页"), *details=new QPushButton("查看明细");
    bar->addWidget(hint); bar->addStretch(); bar->addWidget(prev); bar->addWidget(next); bar->addWidget(details);
    details->setVisible(!logs);
    if (logs) {
        auto *closeButton = new QPushButton("关闭", dialog);
        closeButton->setAutoDefault(false);
        bar->addWidget(closeButton);
        connect(closeButton, &QPushButton::clicked, dialog, &QDialog::reject);
    }
    layout->addLayout(bar);
    auto load=[=](int offset) {
        if (from->date()>to->date()) { hint->setText("起始日期不能晚于结束日期"); return; }
        query->setEnabled(false); prev->setEnabled(false); next->setEnabled(false);
        QPointer<QDialog> guard(dialog);
        send({{"cmd",logs?"audit":"history"},{"offset",offset},{"search",search->text()},
              {"machine",machine->currentData().toInt()},{"method",method->currentData().toString()},
              {"from",from->date().startOfDay().toSecsSinceEpoch()},{"to",to->date().endOfDay().toSecsSinceEpoch()}},
             [=](const QJsonObject &res) {
            if (!guard) return;
            query->setEnabled(true);
            if (!res["ok"].toBool()) {hint->setText(res["error"].toString());return;}
            auto data=res["data"].toObject();
            auto rows=data["rows"].toArray();
            table->setProperty("offset",offset);
            table->setRowCount(0);
            for (auto v:rows) {
                auto r=v.toObject();
                QStringList fields{dateTime(r["at"].toInteger())};
                auto actor=operatorName(r["actor"].toString());
                if (logs) fields<<actor<<r["action"].toString()<<r["details"].toString();
                else fields<<r["name"].toString()<<(r["machine"].toInt()?QString::number(r["machine"].toInt()):"—")
                    <<payment(r["method"].toString())<<money(r["amount"].toInteger())<<money(r["bonus"].toInteger())<<actor;
                int i=table->rowCount();
                table->insertRow(i);
                for (int j=0;j<fields.size();++j) table->setItem(i,j,new QTableWidgetItem(fields[j]));
                table->item(i,0)->setData(Qt::UserRole,r);
            }
            if (!rows.isEmpty()) table->selectRow(0);
            hint->setText(rows.isEmpty()?"没有匹配记录":QString("第 %1 页   ·   本页 %2 条").arg(offset/50+1).arg(rows.size()));
            prev->setEnabled(offset>0); next->setEnabled(data["more"].toBool());
            details->setEnabled(!rows.isEmpty());
        });
    };
    connect(query,&QPushButton::clicked,dialog,[=]{load(0);});
    connect(search,&QLineEdit::returnPressed,query,&QPushButton::click);
    connect(prev,&QPushButton::clicked,dialog,[=]{load(table->property("offset").toInt()-50);});
    connect(next,&QPushButton::clicked,dialog,[=]{load(table->property("offset").toInt()+50);});
    if (!logs) {
        connect(table,&QTableWidget::cellDoubleClicked,details,&QPushButton::click);
        connect(details,&QPushButton::clicked,dialog,[=] {
            auto *item=table->item(table->currentRow(),0);
            if (!item) return;
            const auto r=item->data(Qt::UserRole).toJsonObject();
            if (r["method"]=="recharge") {
                QMessageBox box(QMessageBox::Information,"充值明细",QString("会员 #%1   %2\n实充 ¥ %3  ·  赠送 ¥ %4\n合计到账 ¥ %5\n流水号 %6")
                    .arg(r["member"].toInt()).arg(r["name"].toString(),money(r["amount"].toInteger()),money(r["bonus"].toInteger()),
                        money(r["amount"].toInteger()+r["bonus"].toInteger()),r["txn"].toString("历史记录")),QMessageBox::Ok,dialog);
                box.setTextFormat(Qt::PlainText); box.exec(); return;
            }
            send({{"cmd","receipt"},{"session_id",r["id"]}},[this,guard=QPointer<QDialog>(dialog)](const QJsonObject &res){
                if (!guard || !guard->isVisible()) return;
                if (!res["ok"].toBool()) { showError(res); return; }
                auto r=res["data"].toObject();
                showReceipt(r,r["method"].toString(),false);
            });
        });
    }
    load(0);
    dialog->open();
}
