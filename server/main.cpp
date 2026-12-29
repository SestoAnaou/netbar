#include "server.h"
#include <QCoreApplication>

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    // 参数：计费单元秒数，默认900（15分钟）；演示时可传 10
    int unit = argc > 1 ? QString(argv[1]).toInt() : 900;
    if (unit <= 0) unit = 900;

    Billing billing(unit);
    Server server(&billing);
    QString err;
    if (!billing.open("netbar.db", err)) { qCritical() << "数据库打开失败:" << err; return 1; }
    if (!server.listen(9000)) { qCritical() << "端口9000监听失败"; return 1; }
    server.connectToAi(QStringLiteral("127.0.0.1"), 9100);
    qInfo() << "服务端已启动，端口 9000，计费单元(秒):" << unit;
    return app.exec();
}
