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
            o[r.fieldName(i)] = QJsonValue::fromVariant(q.value(i));
        out.append(o);
    }
    return out;
}

bool Billing::open(const QString &path, QString &err) {
    m_db = QSqlDatabase::addDatabase("QSQLITE");
    m_db.setDatabaseName(path);
    if (!m_db.open()) { err = m_db.lastError().text(); return false; }

    const QStringList ddl = {
        "CREATE TABLE IF NOT EXISTS machine(id INTEGER PRIMARY KEY, unit_price INTEGER NOT NULL)",
        "CREATE TABLE IF NOT EXISTS member(id INTEGER PRIMARY KEY, name TEXT NOT NULL,"
        " balance INTEGER NOT NULL DEFAULT 0 CHECK(balance>=0))",
        "CREATE TABLE IF NOT EXISTS session(id INTEGER PRIMARY KEY, machine_id INTEGER NOT NULL,"
        " member_id INTEGER, start_time INTEGER NOT NULL, end_time INTEGER,"
        " unit_sec INTEGER NOT NULL, unit_price INTEGER NOT NULL, fee INTEGER NOT NULL)",
        "CREATE TABLE IF NOT EXISTS bill(id INTEGER PRIMARY KEY, session_id INTEGER UNIQUE NOT NULL,"
        " amount INTEGER NOT NULL, method TEXT NOT NULL, paid_time INTEGER NOT NULL)",
        // 数据库层保证：一台机器、一个会员同时只能有一条未结算记录
        "CREATE UNIQUE INDEX IF NOT EXISTS u_machine ON session(machine_id) WHERE end_time IS NULL",
        "CREATE UNIQUE INDEX IF NOT EXISTS u_member ON session(member_id) WHERE end_time IS NULL"
    };
    for (const auto &s : ddl) {
        QSqlQuery q(m_db);
        if (!q.exec(s)) { err = q.lastError().text(); return false; }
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

    // 重启恢复：重建内存中的队列，并补算停机期间的费用
    QSqlQuery q = run("SELECT id,start_time,unit_sec,unit_price,fee,member_id"
                      " FROM session WHERE end_time IS NULL");
    while (q.next()) {
        const int sid = q.value(0).toInt();
        const qint64 price = q.value(3).toLongLong(), fee = q.value(4).toLongLong();
        const qint64 next = q.value(1).toLongLong() + fee / price * q.value(2).toLongLong();
        m_sessions[sid] = {next, price, fee, q.value(5).toInt(), q.value(2).toLongLong()};
        m_queue.emplace(next, sid);
    }
    m_last = nowSec();
    chargeDue(m_last);
    QList<int> ids;
    for (const auto &p : m_sessions) ids << p.first;
    for (int sid : ids) watchBalance(sid);
    m_timer.start(500);
    return true;
}

void Billing::onTimer() {
    const qint64 now = nowSec();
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
        if (s.member) {
            QSqlQuery q = run("SELECT balance FROM member WHERE id=?", {s.member});
            if (q.next() && q.value(0).toLongLong() < s.fee + s.price) {
                autoStop(sid);      // 余额不够下一单元
                continue;
            }
        }
        if (!run("UPDATE session SET fee=? WHERE id=?", {s.fee + s.price, sid}).isActive()) {
            m_queue.emplace(now + 1, sid);   // 写库失败，稍后重试
            continue;
        }
        s.fee += s.price;
        s.next += s.unit;
        m_queue.emplace(s.next, sid);
        watchBalance(sid);
    }
}

// 余额撑不到下一单元时，在时间轮上挂“提醒”和“到时下机”
void Billing::watchBalance(int sid) {
    auto it = m_sessions.find(sid);
    if (it == m_sessions.end() || !it->second.member) return;
    const Session s = it->second;
    m_wheel.cancel(sid * 2LL);
    m_wheel.cancel(sid * 2LL + 1);
    QSqlQuery q = run("SELECT balance FROM member WHERE id=?", {s.member});
    if (!q.next() || q.value(0).toLongLong() >= s.fee + s.price) return;
    const qint64 left = s.next - nowSec();
    m_wheel.add(sid * 2LL, left - s.unit / 3, [this, sid] {
        emit event({{"event", "low_balance"}, {"session_id", sid}});
    });
    m_wheel.add(sid * 2LL + 1, left, [this, sid] { autoStop(sid); });
}

void Billing::autoStop(int sid) {
    if (!m_sessions.count(sid)) return;
    qint64 fee = 0;
    QString err;
    if (stop(sid, "balance", fee, err))
        emit event({{"event", "auto_stop"}, {"session_id", sid}, {"fee", fee}});
    else
        m_wheel.add(sid * 2LL + 1, 5, [this, sid] { autoStop(sid); });
}

// 结算事务：关闭记录、扣余额、写账单，要么全成功，要么全回滚
bool Billing::stop(int sid, const QString &method, qint64 &fee, QString &err) {
    auto it = m_sessions.find(sid);
    if (it == m_sessions.end()) { err = "记录不存在或已结算"; return false; }
    const Session s = it->second;
    fee = s.fee;
    const QString pay = s.member ? "balance" : method;
    if (!s.member && pay != "cash" && pay != "qrcode") { err = "请选择 cash 或 qrcode"; return false; }
    if (!m_db.transaction()) { err = "无法开启事务"; return false; }

    const qint64 now = nowSec();
    bool ok = run("UPDATE session SET end_time=? WHERE id=? AND end_time IS NULL", {now, sid})
                  .numRowsAffected() == 1;
    if (ok && s.member)
        ok = run("UPDATE member SET balance=balance-? WHERE id=? AND balance>=?",
                 {fee, s.member, fee}).numRowsAffected() == 1;
    if (ok)
        ok = run("INSERT INTO bill(session_id,amount,method,paid_time) VALUES(?,?,?,?)",
                 {sid, fee, pay, now}).isActive();
    if (!ok || !m_db.commit()) {
        m_db.rollback();
        err = "结算失败，已回滚";
        return false;
    }

    // 提交成功后才修改内存状态
    for (auto q = m_queue.begin(); q != m_queue.end(); ++q)
        if (q->second == sid) { m_queue.erase(q); break; }
    m_wheel.cancel(sid * 2LL);
    m_wheel.cancel(sid * 2LL + 1);
    m_sessions.erase(sid);
    return true;
}

QJsonObject Billing::handle(const QJsonObject &req) {
    const QString cmd = req["cmd"].toString();
    auto ok = [](const QJsonValue &d) { return QJsonObject{{"ok", true}, {"data", d}}; };
    auto fail = [](const QString &e) { return QJsonObject{{"ok", false}, {"error", e}}; };

    if (cmd == "machines")
        return ok(rows("SELECT m.id, m.unit_price, m.area, m.cpu, m.gpu, m.memory,"
                       " s.id AS session_id, s.member_id, s.start_time, s.fee"
                       " FROM machine m LEFT JOIN session s ON s.machine_id=m.id AND s.end_time IS NULL"
                       " ORDER BY m.id"));
    if (cmd == "members")
        return ok(rows("SELECT id,name,balance FROM member ORDER BY id"));
    if (cmd == "add_member") {
        const QString name = req["name"].toString().trimmed();
        if (name.isEmpty()) return fail("姓名不能为空");
        QSqlQuery q = run("INSERT INTO member(name) VALUES(?)", {name});
        return q.isActive() ? ok(q.lastInsertId().toInt()) : fail("添加失败");
    }
    if (cmd == "recharge") {
        const int member = req["member_id"].toInt();
        const qint64 amount = req["amount"].toInteger();
        if (amount <= 0 || amount > 1000000) return fail("金额无效");
        if (run("UPDATE member SET balance=balance+? WHERE id=?", {amount, member}).numRowsAffected() != 1)
            return fail("会员不存在");
        for (const auto &p : m_sessions)
            if (p.second.member == member) watchBalance(p.first);
        return ok(true);
    }
    if (cmd == "start") {
        const int machine = req["machine_id"].toInt(), member = req["member_id"].toInt(); // 0=散客
        QSqlQuery m = run("SELECT unit_price FROM machine WHERE id=?", {machine});
        if (!m.next()) return fail("机位不存在");
        const qint64 price = m.value(0).toLongLong(), now = nowSec();
        if (member) {
            QSqlQuery b = run("SELECT balance FROM member WHERE id=?", {member});
            if (!b.next()) return fail("会员不存在");
            if (b.value(0).toLongLong() < price) return fail("余额不足，请先充值");
        }
        QSqlQuery q = run("INSERT INTO session(machine_id,member_id,start_time,unit_sec,unit_price,fee)"
                          " VALUES(?,?,?,?,?,?)",
                          {machine, member ? QVariant(member) : QVariant(), now, m_unit, price, price});
        if (!q.isActive()) return fail("机位占用或该会员已在上机");
        const int sid = q.lastInsertId().toInt();
        m_sessions[sid] = {now + m_unit, price, price, member, m_unit};
        m_queue.emplace(now + m_unit, sid);
        watchBalance(sid);
        return ok(sid);
    }
    if (cmd == "stop") {
        qint64 fee = 0;
        QString err;
        if (!stop(req["session_id"].toInt(), req["method"].toString(), fee, err)) return fail(err);
        return ok(QJsonObject{{"fee", fee}});
    }
    if (cmd == "report") {   // from/to 为秒级时间戳
        const QVariantList range = {req["from"].toInteger(), req["to"].toInteger(nowSec())};
        return ok(QJsonObject{
            {"daily", rows("SELECT date(b.paid_time,'unixepoch','localtime') AS day, COUNT(*) AS orders,"
                           " SUM(b.amount) AS income, SUM(s.end_time-s.start_time) AS seconds FROM bill b"
                           " JOIN session s ON s.id=b.session_id WHERE b.paid_time BETWEEN ? AND ?"
                           " GROUP BY day ORDER BY day DESC", range)},
            {"monthly", rows("SELECT strftime('%Y-%m',b.paid_time,'unixepoch','localtime') AS month,"
                             " COUNT(*) AS orders, SUM(b.amount) AS income,"
                             " SUM(s.end_time-s.start_time) AS seconds FROM bill b"
                             " JOIN session s ON s.id=b.session_id WHERE b.paid_time BETWEEN ? AND ?"
                             " GROUP BY month ORDER BY month DESC", range)},
            {"machines", rows("SELECT s.machine_id, COUNT(*) AS orders, SUM(b.amount) AS income,"
                              " SUM(s.end_time-s.start_time) AS seconds FROM bill b"
                              " JOIN session s ON s.id=b.session_id WHERE b.paid_time BETWEEN ? AND ?"
                              " GROUP BY s.machine_id ORDER BY s.machine_id", range)},
            {"payments", rows("SELECT method, COUNT(*) AS orders, SUM(amount) AS income FROM bill"
                              " WHERE paid_time BETWEEN ? AND ? GROUP BY method ORDER BY income DESC", range)}});
    }
    return fail("未知命令");
}
