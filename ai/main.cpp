#include "aiserver.h"
#include <QCoreApplication>

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    bool validPort = false;
    const quint16 port = qEnvironmentVariable("NETBAR_AI_PORT", QStringLiteral("9100")).toUShort(&validPort);
    if (!validPort || port == 0) {
        qCritical() << "NETBAR_AI_PORT 必须是 1～65535 的端口号";
        return 1;
    }

    AiServer server;
    if (!server.listen(port)) {
        qCritical() << "AI 端监听失败，端口:" << port;
        return 1;
    }
    qInfo() << "AI 端已启动，监听本机端口" << port;
    qInfo() << "API:" << qEnvironmentVariable("NETBAR_AI_BASE_URL", QStringLiteral("https://api.deepseek.com"))
            << "模型:" << qEnvironmentVariable("NETBAR_AI_MODEL", QStringLiteral("deepseek-flash"));
    if (qEnvironmentVariableIsEmpty("NETBAR_AI_API_KEY"))
        qInfo() << "未设置环境变量密钥；可在 UI 的 AI 页面临时填写，密钥不会持久化";
    return app.exec();
}
