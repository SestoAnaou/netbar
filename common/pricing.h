#pragma once
#include <QTimeZone>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>

namespace Pricing {
inline int zone(int id) { return id<=4 ? 0 : id<=8 ? 1 : id<=10 ? 2 : 3; }
inline QString priceKey(int id) { return "p"+QString::number(zone(id)); }
inline QJsonObject defaults() {
    QJsonArray plans, gifts, levels;
    auto plan = [&](QString name,int minutes,int a,int b,int c,int d,int start=0,int end=0) {
        plans.append(QJsonObject{{"name",name},{"minutes",minutes},{"start",start},{"end",end},
            {"p0",100*a},{"p1",100*b},{"p2",100*c},{"p3",100*d},{"enabled",true}});
    };
    plan("3 小时",180,10,15,20,25);
    plan("5 小时",300,16,24,32,40);
    plan("10 小时",600,30,45,60,75);
    plan("通宵包夜",0,25,35,45,55,1320,480);
    plan("深夜特惠",0,15,22,30,38,0,480);
    plan("早场特惠",0,10,15,20,25,480,720);
    plan("24 小时",1440,49,74,98,123);
    for (auto pair : {std::pair{30,3},{50,10},{100,25},{200,60},{300,105},{500,200}})
        gifts.append(QJsonObject{{"amount",pair.first*100},{"bonus",pair.second*100},{"enabled",true}});
    auto level = [&](QString name,int paid,int percent) {
        levels.append(QJsonObject{{"name",name},{"paid",paid*100},{"percent",percent},{"enabled",true}});
    };
    level("普通",0,100); level("白银",100,95); level("黄金",300,90);
    level("铂金",500,85); level("钻石",1000,80); level("黑金",3000,75);
    return {{"plans",plans},{"gifts",gifts},{"levels",levels},{"version",1}};
}
inline QJsonObject level(const QJsonObject &rules,qint64 paid) {
    QJsonObject result;
    for (auto v : rules["levels"].toArray()) {
        auto r=v.toObject();
        if (r["enabled"].toBool() && r["paid"].toInteger()<=paid &&
            (result.isEmpty() || r["paid"].toInteger()>result["paid"].toInteger())) result=r;
    }
    return result;
}
inline qint64 bonus(const QJsonObject &rules,qint64 amount) {
    for (auto v : rules["gifts"].toArray()) {
        const auto r=v.toObject();
        if (r["enabled"].toBool() && r["amount"].toInteger()==amount) return r["bonus"].toInteger();
    }
    return 0;
}
inline qint64 rate(qint64 base,int percent) { return qMax<qint64>(1,(base*percent+50)/100); }
// 固定时段采用左闭右开区间，跨午夜时按当地日历确定结束日期。
inline qint64 deadline(const QJsonObject &plan,const QDateTime &now) {
    const int minutes=plan["minutes"].toInt();
    if (minutes) return now.toSecsSinceEpoch()+minutes*60LL;
    const int start=plan["start"].toInt(), end=plan["end"].toInt();
    const int t=now.time().hour()*60+now.time().minute();
    if (start<end ? (t<start || t>=end) : (t<start && t>=end)) return 0;
    return QDateTime(now.date().addDays(t>=end),QTime(end/60,end%60),now.timeZone()).toSecsSinceEpoch();
}
inline QString validate(const QJsonObject &rules) {
    auto valid=[](QJsonValue v,int min,int max) { return v.toInt(-1)>=min && v.toInt(-1)<=max; };
    for (auto key : {"plans","levels","gifts"}) {
        if (!rules[key].isArray() || rules[key].toArray().size()>60) return "每类最多 60 条规则";
        for (auto v : rules[key].toArray())
            if (!v.toObject()["enabled"].isBool()) return "启用状态无效";
    }
    QSet<QString> names;
    for (auto v : rules["plans"].toArray()) {
        const auto r=v.toObject();
        auto name=r["name"].toString();
        if (name.trimmed().isEmpty() || name.size()>20 || names.contains(name)) return "套餐名称不能为空、重复或超过 20 字";
        names.insert(name);
        if (!valid(r["minutes"],0,10080) || !valid(r["start"],0,1439) || !valid(r["end"],0,1439)
            || (!r["minutes"].toInt() && r["start"]==r["end"])) return "请填写有效的套餐时长或起止时间";
        for (auto k : {"p0","p1","p2","p3"}) if (!valid(r[k],1,1000000)) return "各区套餐价须在 0.01 至 10000 元之间";
    }
    QSet<int> amounts;
    for (auto v : rules["gifts"].toArray()) {
        auto r=v.toObject();
        if (!valid(r["amount"],1,1000000) || !valid(r["bonus"],1,1000000)
            || amounts.contains(r["amount"].toInt())) return "充值档位不可重复，金额与赠送均须在 0.01 至 10000 元之间";
        amounts.insert(r["amount"].toInt());
    }
    amounts.clear(); names.clear();
    bool base=false;
    for (auto v : rules["levels"].toArray()) {
        auto r=v.toObject();
        auto name=r["name"].toString();
        if (!valid(r["paid"],0,100000000) || !valid(r["percent"],1,100) || amounts.contains(r["paid"].toInt())
            || name.trimmed().isEmpty() || name.size()>12 || names.contains(name)) return "等级名称或门槛重复或无效，实付比例应为 1 至 100";
        names.insert(name);
        amounts.insert(r["paid"].toInt());
        if (!r["paid"].toInt() && r["enabled"].toBool()) base=true;
    }
    if (!base) return "请保留一个启用的 0 元基础等级";
    return {};
}
}
