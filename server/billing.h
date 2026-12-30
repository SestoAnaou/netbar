#pragma once
#include "timewheel.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTimer>
#include <map>

// 计费规则：按单元预计费（上机即收第1个单元），金额单位为“分”
class Billing : public QObject {
    Q_OBJECT
public:
    explicit Billing(int unitSec, QObject *parent = nullptr);
    bool open(const QString &path, QString &err);
    QJsonObject handle(const QJsonObject &req, const QString &actor = {});
    bool needsSetup();
    QJsonObject authenticate(const QJsonObject &req);
    bool audit(const QString &actor, const QString &action, const QString &details);
    void advanceTo(qint64 now);
signals:
    void event(const QJsonObject &msg);   // 推送给所有UI端
private:
    struct Session { qint64 next; qint64 price; qint64 fee; int member; qint64 unit; QString expiryMethod; };
    QJsonObject m_rules;
    void watchPlan(int sid);

    QJsonObject receipt(int sid);
    QJsonObject history(const QJsonObject &req, bool logs);
    void onTimer();
    void chargeDue(qint64 now);
    void watchBalance(int sid);
    bool stop(int sid, const QString &method, qint64 &fee, QString &err, qint64 ended=0, const QString &actor="系统");
    void autoStop(int sid);
    QSqlQuery run(const QString &sql, const QVariantList &args = {});
    QJsonArray rows(const QString &sql, const QVariantList &args = {});

    QSqlDatabase m_db;
    QTimer m_timer;
    TimeWheel m_wheel;                      // 提醒、到时下机
    std::multimap<qint64, int> m_queue;     // 有序计费队列：下次扣费时间 -> 记录号
    std::map<int, Session> m_sessions;
    int m_unit;
    qint64 m_last = 0;
};
