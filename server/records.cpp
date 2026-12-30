#include "billing.h"
#include <QDateTime>
#include <QPasswordDigestor>
#include <QUuid>

namespace {
QByteArray hashPassword(const QString &password, const QByteArray &salt) {
    return QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256,password.toUtf8(),salt,600000,32);
}
QJsonObject failure(const QString &message) { return {{"ok",false},{"error",message}}; }
QJsonObject success(QJsonValue data) { return {{"ok",true},{"data",data}}; }
}

bool Billing::needsSetup() {
    auto q=run("SELECT COUNT(*) FROM operators");
    return q.next() && q.value(0).toInt()==0;
}

bool Billing::audit(const QString &actor,const QString &action,const QString &details) {
    return run("INSERT INTO audit_log(at,actor,action,details) VALUES(?,?,?,?)",
               {QDateTime::currentSecsSinceEpoch(),actor,action,details}).isActive();
}

QJsonObject Billing::authenticate(const QJsonObject &req) {
    const auto password=req["password"].toString();
    if (password.size()>128) return failure("密码过长");
    if (req["cmd"]=="setup") {
        if (!needsSetup()) return failure("账号已经初始化，请重新连接");
        const auto cashier=req["cashier"].toString();
        if (password.trimmed().size()<8 || cashier.trimmed().size()<8 || cashier.size()>128 || password==cashier)
            return failure("两个密码应不同，长度为 8 至 128 位");
        if (!m_db.transaction()) return failure("无法初始化");
        for (const QString role : {"admin","cashier"}) {
            auto salt=QUuid::createUuid().toRfc4122();
            auto digest=hashPassword(role=="admin" ? password : cashier,salt);
            if (digest.size()!=32 || !run("INSERT INTO operators VALUES(?,?,?)",{role,salt,digest}).isActive()) {
                m_db.rollback(); return failure("账号创建失败");
            }
        }
        if (!audit("admin","初始化并登录","建立管理员和收银员账号") || !m_db.commit()) {
            m_db.rollback(); return failure("初始化失败");
        }
        return success("admin");
    }
    const auto role=req["role"].toString();
    auto q=run("SELECT salt,digest FROM operators WHERE role=?",{role});
    if (!q.next() || q.value(1).toByteArray()!=hashPassword(password,q.value(0).toByteArray()))
        return failure("账号或密码错误");
    if (!audit(role,"登录","本机工作站")) return failure("无法记录登录");
    return success(role);
}

// 预览和历史共用开机时锁定的价格。旧套餐没有原价快照时不推算优惠。
QJsonObject Billing::receipt(int sid) {
    auto data=rows("SELECT s.id,s.machine_id,s.member_id,COALESCE(m.name,'散客') AS name,s.start_time,"
                   " s.end_time,s.unit_sec,s.unit_price,s.base,s.plan,s.plan_fee,s.expires,s.tier,s.percent,"
                   " s.fee,b.method,b.bonus,b.balance_after,b.actor,m.balance,m.bonus AS available_bonus"
                   " FROM session s LEFT JOIN member m ON m.id=s.member_id LEFT JOIN bill b ON b.session_id=s.id"
                   " WHERE s.id=?",{sid});
    if (data.isEmpty()) return {};
    auto r=data.first().toObject();
    const auto fee=r["fee"].toInteger();
    if (r["end_time"].isNull()) {
        r["end_time"]=QDateTime::currentSecsSinceEpoch();
        auto bonus=qMin(fee,r["available_bonus"].toInteger());
        r["bonus"]=bonus;
        if (r["member_id"].toInt()) r["balance_after"]=r["balance"].toInteger()-fee;
        r["quote"]=QString("%1/%2/%3/%4").arg(sid).arg(fee).arg(bonus).arg(r["balance"].toInteger());
    }
    r.remove("balance");
    r.remove("available_bonus");
    if (r["plan"].toString().isEmpty() || !r["plan_fee"].isNull()) {
        auto timed=fee-r["plan_fee"].toInteger();
        auto units=timed/r["unit_price"].toInteger();
        r["units"]=units;
        r["timed"]=timed;
        if (!r["base"].isNull()) r["discount"]=units*r["base"].toInteger()-timed;
    }
    return r;
}

QJsonObject Billing::history(const QJsonObject &req,bool logs) {
    const auto from=req["from"].toInteger(), to=req["to"].toInteger(QDateTime::currentSecsSinceEpoch());
    if (from>to) return failure("日期范围无效");
    const auto term=req["search"].toString(QStringLiteral("")).trimmed();
    const auto offset=qMax(0,req["offset"].toInt());
    QJsonArray result;
    if (logs) {
        result=rows("SELECT at,actor,action,details FROM audit_log WHERE at BETWEEN ? AND ?"
                    " AND instr(actor||action||details,?)>0 ORDER BY id DESC LIMIT 51 OFFSET ?",{from,to,term,offset});
    } else {
        const auto method=req["method"].toString(QStringLiteral(""));
        const int machine=req["machine"].toInt();
        result=rows("SELECT * FROM (SELECT s.id AS id,b.paid_time AS at,s.machine_id AS machine,s.member_id AS member,"
                    " COALESCE(m.name,'散客') AS name,b.method,b.amount,b.bonus,b.actor,NULL AS txn"
                    " FROM bill b JOIN session s ON b.session_id=s.id LEFT JOIN member m ON m.id=s.member_id"
                    " WHERE b.paid_time BETWEEN ? AND ? UNION ALL"
                    " SELECT r.rowid,r.paid_time,0,r.member_id,m.name,'recharge',r.amount,r.bonus,r.actor,r.txn"
                    " FROM recharge_log r JOIN member m ON m.id=r.member_id WHERE r.paid_time BETWEEN ? AND ?)"
                    " WHERE (instr(name,?)>0 OR CAST(member AS TEXT)=? OR txn=?)"
                    " AND (?=0 OR machine=?) AND (?='' OR method=?) ORDER BY at DESC,method,id DESC LIMIT 51 OFFSET ?",
                    {from,to,from,to,term,term,term,machine,machine,method,method,offset});
    }
    const bool more=result.size()>50;
    if (more) result.removeLast();
    return success(QJsonObject{{"rows",result},{"more",more}});
}
