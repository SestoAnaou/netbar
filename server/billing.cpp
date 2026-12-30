#include "pricing.h"
#include <QJsonDocument>
#include "billing.h"
#include <QDateTime>
#include <QSet>
#include <QSqlError>
#include <QSqlRecord>

static qint64 nowSec() { return QDateTime::currentSecsSinceEpoch(); }

Billing::Billing(int unitSec, QObject *parent) : QObject(parent), m_unit(unitSec) {
    connect(&m_timer, &QTimer::timeout, this, &Billing::onTimer);
}

QSqlQuery Billing::run(const QString &sql, const QVariantList &args) {
    QSqlQuery q(m_db);
    q.prepare(sql);
    for (const auto &a : args) q.addBindValue(a);
    if (!q.exec()) qWarning() << "SQL错误:" << q.lastError().text() << sql;
    return q;
}

QJsonArray Billing::rows(const QString &sql, const QVariantList &args) {
    QJsonArray out;
    QSqlQuery q = run(sql, args);
    while (q.next()) {
        QJsonObject o;
        const QSqlRecord r = q.record();
        for (int i = 0; i < r.count(); ++i)
            o[r.fieldName(i)] = q.isNull(i) ? QJsonValue(QJsonValue::Null) : QJsonValue::fromVariant(q.value(i));
        out.append(o);
    }
    return out;
}

bool Billing::open(const QString &path, QString &err) {
    m_db = QSqlDatabase::addDatabase("QSQLITE");
    m_db.setDatabaseName(path);
    if (!m_db.open()) { err = m_db.lastError().text(); return false; }

    const QStringList ddl = {
        "CREATE TABLE IF NOT EXISTS operators(role TEXT PRIMARY KEY,salt BLOB NOT NULL,digest BLOB NOT NULL)",
        "CREATE TABLE IF NOT EXISTS audit_log(id INTEGER PRIMARY KEY,at INTEGER,actor TEXT,action TEXT,details TEXT)",
        "CREATE TABLE IF NOT EXISTS pricing(id INTEGER PRIMARY KEY, config TEXT NOT NULL)",
        "CREATE TABLE IF NOT EXISTS machine(id INTEGER PRIMARY KEY, unit_price INTEGER NOT NULL)",
        "CREATE TABLE IF NOT EXISTS member(id INTEGER PRIMARY KEY, name TEXT NOT NULL,"
        " balance INTEGER NOT NULL DEFAULT 0 CHECK(balance>=0))",
        "CREATE TABLE IF NOT EXISTS session(id INTEGER PRIMARY KEY, machine_id INTEGER NOT NULL,"
        " member_id INTEGER, start_time INTEGER NOT NULL, end_time INTEGER,"
        " unit_sec INTEGER NOT NULL, unit_price INTEGER NOT NULL, fee INTEGER NOT NULL)",
        "CREATE TABLE IF NOT EXISTS bill(id INTEGER PRIMARY KEY, session_id INTEGER UNIQUE NOT NULL,"
        " amount INTEGER NOT NULL, method TEXT NOT NULL, paid_time INTEGER NOT NULL)",
        "CREATE TABLE IF NOT EXISTS recharge_log(member_id INTEGER,amount INTEGER,paid_time INTEGER)",
        "CREATE INDEX IF NOT EXISTS recharge_member ON recharge_log(member_id)",
        "CREATE INDEX IF NOT EXISTS recharge_time ON recharge_log(paid_time)",
        "CREATE INDEX IF NOT EXISTS bill_time ON bill(paid_time)",
        // 数据库层保证：一台机器、一个会员同时只能有一条未结算记录
        "CREATE UNIQUE INDEX IF NOT EXISTS u_machine ON session(machine_id) WHERE end_time IS NULL",
        "CREATE UNIQUE INDEX IF NOT EXISTS u_member ON session(member_id) WHERE end_time IS NULL"
    };
    for (const auto &s : ddl) {
        QSqlQuery q(m_db);
        if (!q.exec(s)) { err = q.lastError().text(); return false; }
    }

    // 旧余额全部视为本金，历史账单不追溯优惠。每次启动只补缺失字段。
    auto addColumn = [&](QString table, QString field, QString type) {
        auto columns=run("PRAGMA table_info("+table+")");
        while (columns.next()) if (columns.value(1).toString()==field) return true;
        auto alter=run("ALTER TABLE "+table+" ADD COLUMN "+field+" "+type);
        if (!alter.isActive()) err=alter.lastError().text();
        return alter.isActive();
    };
    if (!addColumn("recharge_log","txn","TEXT") || !addColumn("recharge_log","actor","TEXT")
        || !addColumn("bill","actor","TEXT") || !addColumn("bill","balance_after","INTEGER")
        || !addColumn("session","base","INTEGER") || !addColumn("session","plan_fee","INTEGER")
        || !addColumn("session","tier","TEXT") || !addColumn("session","percent","INTEGER")
        || !run("CREATE UNIQUE INDEX IF NOT EXISTS recharge_txn ON recharge_log(txn)").isActive()) {
        if (err.isEmpty()) err="无法初始化交易索引";
        return false;
    }
    for (auto table : {"member","recharge_log","bill"})
        if (!addColumn(table,"bonus","INTEGER NOT NULL DEFAULT 0")) return false;
    if (!addColumn("session","next_at","INTEGER") || !addColumn("session","plan","TEXT")
        || !addColumn("session","expires","INTEGER") || !addColumn("session","expiry_method","TEXT")) return false;
    {
        auto config=run("SELECT config FROM pricing WHERE id=1");
        if (!config.isActive()) { err=config.lastError().text(); return false; }
        m_rules=config.next() ? QJsonDocument::fromJson(config.value(0).toByteArray()).object() : Pricing::defaults();
        err=Pricing::validate(m_rules);
        if (!err.isEmpty()) return false;
    }

    // 兼容旧数据库：保留已有账单和机位价格，再补齐展示所需配置字段。
    QSet<QString> machineColumns;
    QSqlQuery columnQuery = run("PRAGMA table_info(machine)");
    while (columnQuery.next()) machineColumns.insert(columnQuery.value(1).toString());
    auto ensureColumn = [&](const QString &name, const QString &definition) {
        if (machineColumns.contains(name)) return true;
        QSqlQuery alter = run(QStringLiteral("ALTER TABLE machine ADD COLUMN %1 %2").arg(name, definition));
        if (alter.isActive()) return true;
        err = alter.lastError().text();
        return false;
    };
    if (!ensureColumn(QStringLiteral("area"), QStringLiteral("TEXT NOT NULL DEFAULT '大厅'"))
        || !ensureColumn(QStringLiteral("cpu"), QStringLiteral("TEXT NOT NULL DEFAULT ''"))
        || !ensureColumn(QStringLiteral("gpu"), QStringLiteral("TEXT NOT NULL DEFAULT ''"))
        || !ensureColumn(QStringLiteral("memory"), QStringLiteral("TEXT NOT NULL DEFAULT ''"))) return false;

    struct MachineInfo {
        int id;
        int price;
        const char *area;
        const char *cpu;
        const char *gpu;
        const char *memory;
    };
    const MachineInfo machines[] = {
        {1, 100, "大厅·标准区", "i5-12400F", "RTX 3060", "16 GB"},
        {2, 100, "大厅·标准区", "i5-12400F", "RTX 3060", "16 GB"},
        {3, 100, "大厅·标准区", "i5-12400F", "RTX 3060", "16 GB"},
        {4, 100, "大厅·标准区", "i5-12400F", "RTX 3060", "16 GB"},
        {5, 150, "大厅·电竞区", "i5-13400F", "RTX 4060", "16 GB"},
        {6, 150, "大厅·电竞区", "i5-13400F", "RTX 4060", "16 GB"},
        {7, 150, "大厅·电竞区", "i5-13400F", "RTX 4060", "16 GB"},
        {8, 150, "大厅·电竞区", "i5-13400F", "RTX 4060", "16 GB"},
        {9, 200, "包间 A", "i7-13700F", "RTX 4070", "32 GB"},
        {10, 200, "包间 A", "i7-13700F", "RTX 4070", "32 GB"},
        {11, 250, "包间 B", "i7-14700F", "RTX 4070 Super", "32 GB"},
        {12, 250, "包间 B", "i7-14700F", "RTX 4070 Super", "32 GB"}
    };
    for (const auto &machine : machines) {
        run("INSERT OR IGNORE INTO machine(id,unit_price) VALUES(?,?)", {machine.id, machine.price});
        run("UPDATE machine SET area=?,cpu=?,gpu=?,memory=? WHERE id=? AND cpu=''",
            {machine.area, machine.cpu, machine.gpu, machine.memory, machine.id});
    }

    // 基础单价沿用机位表，旧库内每台机的自定义价格保持不变。
    m_rules["rates"]=rows("SELECT id,area,unit_price FROM machine WHERE id BETWEEN 1 AND 12 ORDER BY id");
    m_rules["unit"]=m_unit;
    // 重启恢复：重建内存中的队列，并补算停机期间的费用
    QSqlQuery q = run("SELECT id,start_time,unit_sec,unit_price,fee,member_id,next_at,expiry_method"
                      " FROM session WHERE end_time IS NULL");
    while (q.next()) {
        const int sid = q.value(0).toInt();
        const qint64 price = q.value(3).toLongLong(), fee = q.value(4).toLongLong();
        const qint64 next = !q.value(6).isNull() ? q.value(6).toLongLong() : q.value(1).toLongLong() + fee / price * q.value(2).toLongLong();
        m_sessions[sid] = {next, price, fee, q.value(5).toInt(), q.value(2).toLongLong(), q.value(7).toString()};
        m_queue.emplace(next, sid);
    }
    m_last = nowSec();
    chargeDue(m_last);
    QList<int> ids;
    for (const auto &p : m_sessions) ids << p.first;
    for (int sid : ids) { watchBalance(sid); watchPlan(sid); }
    m_timer.start(500);
    return true;
}

void Billing::onTimer() { advanceTo(nowSec()); }

void Billing::advanceTo(qint64 now) {
    while (m_last < now) {          // 定时器有误差，按真实秒数推进
        ++m_last;
        m_wheel.tick();
        chargeDue(m_last);
    }
}

void Billing::chargeDue(qint64 now) {
    while (!m_queue.empty() && m_queue.begin()->first <= now) {
        const int sid = m_queue.begin()->second;
        m_queue.erase(m_queue.begin());
        Session &s = m_sessions.at(sid);
        if (!s.expiryMethod.isEmpty()) { autoStop(sid); continue; }
        if (s.member) {
            QSqlQuery q = run("SELECT balance FROM member WHERE id=?", {s.member});
            if (!q.next()) { m_queue.emplace(now+1,sid); continue; }
            if (q.value(0).toLongLong() < s.fee + s.price) {
                autoStop(sid);      // 余额不够下一单元
                continue;
            }
        }
        if (!run("UPDATE session SET fee=?,next_at=? WHERE id=?", {s.fee + s.price, s.next+s.unit, sid}).isActive()) {
            m_queue.emplace(now + 1, sid);   // 写库失败，稍后重试
            continue;
        }
        s.fee += s.price;
        s.next += s.unit;
        m_queue.emplace(s.next, sid);
        watchBalance(sid);
    }
}

// 时间轮负责预警，到期由计费队列统一结算。
void Billing::watchBalance(int sid) {
    auto it = m_sessions.find(sid);
    if (it == m_sessions.end() || !it->second.member) return;
    const Session s = it->second;
    m_wheel.cancel(sid * 2LL);
    QSqlQuery q = run("SELECT balance FROM member WHERE id=?", {s.member});
    if (!s.expiryMethod.isEmpty() || !q.next() || q.value(0).toLongLong() >= s.fee + s.price) return;
    const qint64 left = s.next - nowSec();
    m_wheel.add(sid * 2LL, left - s.unit / 3, [this, sid] {
        emit event({{"event", "low_balance"}, {"session_id", sid}});
    });
    // 到期统一由计费队列检查最新余额，避免定时器与队列重复结算。
}

void Billing::watchPlan(int sid) {
    auto q=run("SELECT machine_id,expires FROM session WHERE id=? AND expires>?",{sid,nowSec()});
    if (!q.next()) return;
    const auto left=q.value(1).toLongLong()-nowSec();
    m_wheel.add(-qint64(sid),qMax<qint64>(1,left-900),[this,sid,id=q.value(0).toInt()] {
        emit event({{"event","plan_warning"},{"machine_id",id},{"session_id",sid}});
    });
}

void Billing::autoStop(int sid) {
    if (!m_sessions.count(sid)) return;
    qint64 fee = 0;
    QString err;
    const auto session=m_sessions.at(sid);
    if (stop(sid, session.expiryMethod, fee, err, session.next))
        emit event({{"event", "auto_stop"}, {"session_id", sid}, {"fee", fee}});
    else
        m_queue.emplace(nowSec()+5,sid);
}

// 结算事务：关闭记录、扣余额、写账单，要么全成功，要么全回滚
bool Billing::stop(int sid, const QString &method, qint64 &fee, QString &err, qint64 ended, const QString &actor) {
    auto it = m_sessions.find(sid);
    if (it == m_sessions.end()) { err = "记录不存在或已结算"; return false; }
    const Session s = it->second;
    fee = s.fee;
    const QString pay = s.member ? "balance" : method;
    if (!s.member && pay != "cash" && pay != "qrcode") { err = "请选择 cash 或 qrcode"; return false; }
    if (!m_db.transaction()) { err = "无法开启事务"; return false; }

    const qint64 now = ended ? ended : nowSec();
    bool ok = run("UPDATE session SET end_time=? WHERE id=? AND end_time IS NULL", {now, sid})
                  .numRowsAffected() == 1;
    qint64 bonus=0;
    if (ok && s.member) {
        auto q=run("SELECT bonus FROM member WHERE id=?", {s.member});
        ok=q.next();
        if (ok) {
            bonus=qMin(fee,q.value(0).toLongLong());
            ok=run("UPDATE member SET balance=balance-?,bonus=bonus-? WHERE id=? AND balance>=?",
                   {fee,bonus,s.member,fee}).numRowsAffected()==1;
        }
    }
    if (ok)
        ok = run("INSERT INTO bill(session_id,amount,method,paid_time,bonus,actor,balance_after)"
                 " VALUES(?,?,?,?,?,?,(SELECT balance FROM member WHERE id=?))",
                 {sid,fee,pay,now,bonus,actor,s.member}).isActive()
            && audit(actor,"下机结算",QString("订单 #%1 · 网费 %2 分 · 赠送抵扣 %3 分").arg(sid).arg(fee).arg(bonus));
    if (!ok || !m_db.commit()) {
        m_db.rollback();
        err = "结算失败，已回滚";
        return false;
    }

    // 提交成功后才修改内存状态
    for (auto q = m_queue.begin(); q != m_queue.end(); ++q)
        if (q->second == sid) { m_queue.erase(q); break; }
    m_wheel.cancel(sid * 2LL);
    m_wheel.cancel(-qint64(sid));
    m_sessions.erase(sid);
    return true;
}

QJsonObject Billing::handle(const QJsonObject &req, const QString &actor) {
    const QString cmd = req["cmd"].toString();
    auto ok = [](const QJsonValue &d) { return QJsonObject{{"ok", true}, {"data", d}}; };
    auto fail = [](const QString &e) { return QJsonObject{{"ok", false}, {"error", e}}; };

    if (actor!="admin" && actor!="cashier") return fail("请先登录");
    if ((cmd=="save_pricing" || cmd=="audit") && actor!="admin") return fail("仅管理员可操作");
    if (cmd=="history" || cmd=="audit") return history(req,cmd=="audit");
    if (cmd=="receipt") {
        auto r=receipt(req["session_id"].toInt());
        return r.isEmpty() || r.contains("quote") ? fail("未找到已结算订单") : ok(r);
    }
    if (cmd=="pricing") return ok(m_rules);
    if (cmd=="save_pricing") {
        auto config=req["rules"].toObject();
        if (config["version"]!=m_rules["version"]) return fail("规则已更新，请重新加载");
        auto error=Pricing::validate(config);
        if (!error.isEmpty()) return fail(error);
        const auto rates=config["rates"].toArray(), current=m_rules["rates"].toArray();
        if (rates.size()!=current.size()) return fail("机位数量不匹配");
        QJsonArray next=current;
        for (int i=0;i<rates.size();++i) {
            auto item=current[i].toObject();
            const auto input=rates[i].toObject();
            const int price=input["unit_price"].toInt();
            if (item["id"]!=input["id"] || price<=0 || price>1000000) return fail("机位或基础单价无效");
            item["unit_price"]=price;
            next[i]=item;
        }
        config["rates"]=next;
        config["unit"]=m_unit;
        config["version"]=m_rules["version"].toInt()+1;
        if (!m_db.transaction()) return fail("无法开启规则事务");
        bool saved=true;
        for (auto v:next) {
            auto item=v.toObject();
            if (run("UPDATE machine SET unit_price=? WHERE id=?",
                    {item["unit_price"].toInt(),item["id"].toInt()}).numRowsAffected()!=1) { saved=false; break; }
        }
        QStringList changes;
        if (config["rates"]!=m_rules["rates"]) changes<<"基础费率";
        if (config["plans"]!=m_rules["plans"]) changes<<"套餐";
        if (config["levels"]!=m_rules["levels"]) changes<<"等级";
        if (config["gifts"]!=m_rules["gifts"]) changes<<"充值活动";
        if (!saved || !run("INSERT OR REPLACE INTO pricing(id,config) VALUES(1,?)",
                 {QJsonDocument(config).toJson(QJsonDocument::Compact)}).isActive()
            || !audit(actor,"修改计费规则",QString("%1 · 版本 %2 → %3").arg(changes.join("、")).arg(m_rules["version"].toInt()).arg(config["version"].toInt()))
            || !m_db.commit()) {
            m_db.rollback();
            return fail("保存失败，已回滚");
        }
        m_rules=config;
        emit event({{"event","pricing_changed"}});
        return ok(config);
    }
    if (cmd=="recharge" || cmd=="lookup_recharge") {
        auto txn=req["txn"].toString();
        if (txn.isEmpty() || txn.size()>80) return fail("缺少有效充值流水号");
        auto old=run("SELECT member_id,amount,bonus FROM recharge_log WHERE txn=?",{txn});
        if (!old.isActive()) return fail("暂时无法核对流水");
        if (old.next()) {
            if (old.value(0).toInt()!=req["member_id"].toInt() || old.value(1).toLongLong()!=req["amount"].toInteger())
                return fail("流水号与原交易不符");
            auto amount=old.value(1).toLongLong(), bonus=old.value(2).toLongLong();
            return ok(QJsonObject{{"amount",amount},{"bonus",bonus},{"credited",amount+bonus}});
        }
        if (cmd=="lookup_recharge") return ok(QJsonValue::Null);
    }
    if ((cmd=="start" || cmd=="recharge") && req.contains("version") && req["version"]!=m_rules["version"])
        return fail("计费规则已变化，请重新确认");
    if (cmd=="preview" || cmd=="stop" || cmd=="start" || cmd=="recharge" || cmd=="machines") onTimer();
    if (cmd == "machines")
        return ok(rows("SELECT m.id, m.unit_price, m.area, m.cpu, m.gpu, m.memory,"
                       " s.id AS session_id, s.member_id, s.start_time, s.fee,s.plan,s.expires,s.expiry_method,s.unit_price AS rate,s.unit_sec AS locked_unit,s.next_at,"
                       " COALESCE(s.next_at,s.start_time+s.fee/s.unit_price*s.unit_sec) AS next_charge," 
                       " (SELECT balance FROM member WHERE id=s.member_id) AS available"
                       " FROM machine m LEFT JOIN session s ON s.machine_id=m.id AND s.end_time IS NULL"
                       " ORDER BY m.id"));
    if (cmd == "members") {
        auto members=rows("SELECT id,name,balance,bonus,balance-bonus AS principal,"
                          " COALESCE((SELECT SUM(amount) FROM recharge_log WHERE member_id=member.id),0) AS paid,"
                          " COALESCE((SELECT SUM(fee) FROM session WHERE member_id=member.id AND end_time IS NOT NULL),0) AS spent"
                          " FROM member ORDER BY id");
        for (int i=0;i<members.size();++i) {
            auto member=members[i].toObject();
            auto level=Pricing::level(m_rules,member["paid"].toInteger());
            member["level"]=level["name"];
            member["percent"]=level["percent"];
            members[i]=member;
        }
        return ok(members);
    }
    if (cmd == "add_member") {
        const QString name = req["name"].toString().trimmed();
        if (name.isEmpty()) return fail("姓名不能为空");
        if (!m_db.transaction()) return fail("无法创建会员");
        QSqlQuery q = run("INSERT INTO member(name) VALUES(?)", {name});
        int id=q.lastInsertId().toInt();
        if (!q.isActive() || !audit(actor,"会员开户",QString("会员 #%1").arg(id)) || !m_db.commit()) {
            m_db.rollback(); return fail("添加失败");
        }
        return ok(id);
    }
    if (cmd == "recharge") {
        const int member = req["member_id"].toInt();
        const qint64 amount = req["amount"].toInteger();
        if (amount <= 0 || amount > 1000000) return fail("金额无效");
        const auto bonus=Pricing::bonus(m_rules,amount);
        if (!m_db.transaction()) return fail("无法开启充值事务");
        if (run("UPDATE member SET balance=balance+?,bonus=bonus+? WHERE id=?", {amount+bonus,bonus,member}).numRowsAffected() != 1) {
            m_db.rollback();
            return fail("会员不存在");
        }
        if (!run("INSERT INTO recharge_log(member_id,amount,paid_time,bonus,txn,actor) VALUES(?,?,?,?,?,?)",
                 {member,amount,nowSec(),bonus,req["txn"].toString(),actor}).isActive()
            || !audit(actor,"充值",QString("会员 #%1 · 实充 %2 分 · 赠送 %3 分 · %4").arg(member).arg(amount).arg(bonus).arg(req["txn"].toString()))
            || !m_db.commit()) {
            m_db.rollback();
            return fail("充值失败");
        }
        for (const auto &p : m_sessions)
            if (p.second.member == member) watchBalance(p.first);
        return ok(QJsonObject{{"amount",amount},{"bonus",bonus},{"credited",amount+bonus}});
    }
    if (cmd == "start") {
        const int machine = req["machine_id"].toInt(), member = req["member_id"].toInt(); // 0=散客
        QSqlQuery m = run("SELECT unit_price FROM machine WHERE id=?", {machine});
        if (!m.next()) return fail("机位不存在");
        const auto now=QDateTime::currentDateTime();
        qint64 price=m.value(0).toLongLong(), balance=0;
        QJsonObject tier;
        if (member) {
            auto b=run("SELECT balance,(SELECT COALESCE(SUM(amount),0) FROM recharge_log WHERE member_id=?)"
                       " FROM member WHERE id=?",{member,member});
            if (!b.next()) return fail("会员不存在");
            balance=b.value(0).toLongLong();
            tier=Pricing::level(m_rules,b.value(1).toLongLong());
            price=Pricing::rate(price,tier["percent"].toInt());
        }
        qint64 fee=price, expires=0;
        const auto name=req["plan"].toString();
        QString method;
        if (!name.isEmpty()) {
            for (auto v : m_rules["plans"].toArray()) {
                auto plan=v.toObject();
                if (plan["name"]!=name || !plan["enabled"].toBool()) continue;
                expires=Pricing::deadline(plan,now);
                fee=plan[Pricing::priceKey(machine)].toInteger();
            }
            if (!expires) return fail("套餐已停用或不在可用时段内");
            if (req["stop_at_end"].toBool()) {
                method=member ? "balance" : req["method"].toString();
                if (!member && method!="cash" && method!="qrcode") return fail("请选择到期结算方式");
            }
        }
        if (member && balance<fee) return fail("余额不足，请先充值");
        if (req.contains("rate") && req["rate"].toInteger()!=price) return fail("会员折扣已变化，请刷新后确认");
        const qint64 next=expires ? expires : now.toSecsSinceEpoch()+m_unit;
        if (!m_db.transaction()) return fail("无法上机");
        auto q=run("INSERT INTO session(machine_id,member_id,start_time,unit_sec,unit_price,fee,next_at,plan,expires,expiry_method,base,plan_fee,tier,percent)"
                   " VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?)",{machine,member ? QVariant(member) : QVariant(),now.toSecsSinceEpoch(),
                   m_unit,price,fee,next,name,expires,method,m.value(0),expires ? fee : 0,tier["name"].toString(),tier["percent"].toInt(100)});
        const int sid = q.lastInsertId().toInt();
        if (!q.isActive() || !audit(actor,"上机登记",QString("%1 号机 · 订单 #%2 · %3").arg(machine).arg(sid).arg(name.isEmpty()?"普通计时":name)) || !m_db.commit()) {
            m_db.rollback(); return fail("上机失败，请检查机位和会员是否已在使用");
        }
        m_sessions[sid] = {next, price, fee, member, m_unit,method};
        m_queue.emplace(next, sid);
        watchPlan(sid);
        watchBalance(sid);
        return ok(sid);
    }
    if (cmd=="preview" || cmd=="stop") {
        auto quote=receipt(req["session_id"].toInt());
        if (!quote.contains("quote")) return fail("订单已结算或不存在");
        if (cmd=="preview") return ok(quote);
        if (req["quote"].toString()!=quote["quote"].toString()) return fail("费用或余额已变化，请重新确认结算");
        qint64 fee = 0;
        QString err;
        if (!stop(req["session_id"].toInt(), req["method"].toString(), fee, err,0,actor)) return fail(err);
        return ok(QJsonObject{{"fee", fee}});
    }
    if (cmd == "dashboard") {
        const auto now = QDateTime::currentDateTime();
        const auto start = now.date().startOfDay();
        const QVariantList today{start.toSecsSinceEpoch(), now.toSecsSinceEpoch()};
        auto total = [this](const QString &sql, const QVariantList &range) {
            auto q = run(sql, range);
            return q.next() ? q.value(0).toLongLong() : 0LL;
        };
        return ok(QJsonObject{
            {"hourly", rows("SELECT strftime('%H',paid_time,'unixepoch','localtime') AS hour,"
                            " SUM(amount-bonus) AS income FROM bill WHERE paid_time BETWEEN ? AND ? GROUP BY hour", today)},
            {"previous", total("SELECT SUM(amount-bonus) FROM bill WHERE paid_time BETWEEN ? AND ?",
                               {start.addDays(-1).toSecsSinceEpoch(), now.addDays(-1).toSecsSinceEpoch()})},
            {"recharged", total("SELECT SUM(amount) FROM recharge_log WHERE paid_time BETWEEN ? AND ?", today)},
            {"recent", rows("SELECT s.machine_id, COALESCE(m.name,'散客') AS name,b.amount-b.bonus AS amount,b.method,b.paid_time"
                            " FROM bill b JOIN session s ON s.id=b.session_id LEFT JOIN member m ON m.id=s.member_id"
                            " ORDER BY b.paid_time DESC,b.id DESC LIMIT 5", {})}});
    }
    if (cmd == "report") {   // from/to 为秒级时间戳
        const QVariantList range = {req["from"].toInteger(), req["to"].toInteger(nowSec())};
        return ok(QJsonObject{
            {"credits", rows("SELECT COALESCE(SUM(amount),0) AS paid,COALESCE(SUM(bonus),0) AS gifted FROM recharge_log WHERE paid_time BETWEEN ? AND ?", range)},
            {"daily", rows("SELECT date(b.paid_time,'unixepoch','localtime') AS day, COUNT(*) AS orders,"
                           " SUM(b.amount-b.bonus) AS income, SUM(s.end_time-s.start_time) AS seconds FROM bill b"
                           " JOIN session s ON s.id=b.session_id WHERE b.paid_time BETWEEN ? AND ?"
                           " GROUP BY day ORDER BY day DESC", range)},
            {"monthly", rows("SELECT strftime('%Y-%m',b.paid_time,'unixepoch','localtime') AS month,"
                             " COUNT(*) AS orders, SUM(b.amount-b.bonus) AS income,"
                             " SUM(s.end_time-s.start_time) AS seconds FROM bill b"
                             " JOIN session s ON s.id=b.session_id WHERE b.paid_time BETWEEN ? AND ?"
                             " GROUP BY month ORDER BY month DESC", range)},
            {"machines", rows("SELECT s.machine_id, COUNT(*) AS orders, SUM(b.amount-b.bonus) AS income,"
                              " SUM(s.end_time-s.start_time) AS seconds FROM bill b"
                              " JOIN session s ON s.id=b.session_id WHERE b.paid_time BETWEEN ? AND ?"
                              " GROUP BY s.machine_id ORDER BY s.machine_id", range)},
            {"payments", rows("SELECT method, COUNT(*) AS orders, SUM(amount-bonus) AS income FROM bill"
                              " WHERE paid_time BETWEEN ? AND ? GROUP BY method ORDER BY income DESC", range)}});
    }
    return fail("未知命令");
}
