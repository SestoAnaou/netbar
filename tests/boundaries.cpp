#include "billing.h"
#include "pricing.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QDebug>

#define CHECK(test) do { if (!(test)) { qCritical() << "Failed at" << __LINE__ << #test; return 1; } } while (false)

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    QTemporaryDir temp;
    CHECK(temp.isValid());
    Billing billing(900);
    QString error;
    CHECK(billing.open(temp.filePath("test.db"),error));
    auto call=[&](QJsonObject req) { return billing.handle(req,"admin"); };
    auto seat=[&](int id) {
        return call({{"cmd","machines"}})["data"].toArray().at(id-1).toObject();
    };
    const auto night=Pricing::defaults()["plans"].toArray().at(3).toObject();
    const QDate day(2026,12,31);
    const auto end=QDateTime(day.addDays(1),QTime(8,0));
    CHECK(!Pricing::deadline(night,QDateTime(day,QTime(21,59,59))));
    CHECK(Pricing::deadline(night,QDateTime(day,QTime(22,0)))==end.toSecsSinceEpoch());
    CHECK(Pricing::deadline(night,end.addSecs(-1))==end.toSecsSinceEpoch());
    CHECK(!Pricing::deadline(night,end));

    auto member=call({{"cmd","add_member"},{"name","边界测试"}})["data"].toInt();
    CHECK(member>0);
    auto recharge=[&](QString txn) {
        return call({{"cmd","recharge"},{"member_id",member},{"amount",100},{"txn",txn}})["ok"].toBool();
    };
    CHECK(recharge("first"));
    auto start=call({{"cmd","start"},{"machine_id",1},{"member_id",member}})["data"].toInt();
    CHECK(start>0);
    auto t=seat(1)["start_time"].toInteger();
    auto preview=call({{"cmd","preview"},{"session_id",start}})["data"].toObject();
    billing.advanceTo(t+899);
    CHECK(seat(1)["fee"].toInt()==100);
    CHECK(recharge("last-second"));
    CHECK(recharge("last-second"));
    CHECK(!call({{"cmd","stop"},{"session_id",start},{"quote",preview["quote"]}})["ok"].toBool());
    billing.advanceTo(t+900);
    CHECK(seat(1)["fee"].toInt()==200);
    billing.advanceTo(t+901);
    CHECK(seat(1)["fee"].toInt()==200);
    billing.advanceTo(t+1799);
    CHECK(seat(1)["fee"].toInt()==200);
    billing.advanceTo(t+1800);
    CHECK(seat(1)["session_id"].isNull());
    auto receipt=call({{"cmd","receipt"},{"session_id",start}})["data"].toObject();
    CHECK(receipt["fee"].toInt()==200 && receipt["balance_after"].toInt(-1)==0);
    CHECK(receipt["end_time"].toInteger()==t+1800);
    CHECK(!call({{"cmd","stop"},{"session_id",start},{"quote",preview["quote"]}})["ok"].toBool());
    CHECK(call({{"cmd","history"},{"method","balance"},{"to",t+1800}})["data"].toObject()["rows"].toArray().size()==1);
    return 0;
}
