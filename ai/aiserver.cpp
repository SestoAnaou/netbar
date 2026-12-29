#include "aiserver.h"
#include "protocol.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QTimer>
#include <QUrl>

AiServer::AiServer(QObject *parent) : QObject(parent) {
    m_baseUrl = qEnvironmentVariable("NETBAR_AI_BASE_URL", QStringLiteral("https://api.deepseek.com"));
    while (m_baseUrl.endsWith('/')) m_baseUrl.chop(1);
    m_apiKey = qEnvironmentVariable("NETBAR_AI_API_KEY");
    m_model = qEnvironmentVariable("NETBAR_AI_MODEL", QStringLiteral("deepseek-flash"));
    connect(&m_server, &QTcpServer::newConnection, this, &AiServer::onConnect);
}

bool AiServer::listen(quint16 port) {
    return m_server.listen(QHostAddress::LocalHost, port);
}

void AiServer::onConnect() {
    while (QTcpSocket *client = m_server.nextPendingConnection()) {
        m_buffers[client] = {};
        connect(client, &QTcpSocket::readyRead, this, [this, client] { onRead(client); });
        connect(client, &QTcpSocket::disconnected, this, [this, client] {
            m_buffers.remove(client);
            client->deleteLater();
        });
    }
}

void AiServer::sendError(QTcpSocket *client, const QJsonValue &id, const QString &error) {
    if (client && m_buffers.contains(client)) {
        Protocol::send(client, QJsonObject{{"ok", false}, {"error", error}, {"id", id}});
    }
}

void AiServer::onRead(QTcpSocket *client) {
    QByteArray &buffer = m_buffers[client];
    buffer += client->readAll();
    QJsonObject request;
    bool bad = false;
    while (Protocol::take(buffer, request, bad)) {
        if (request["cmd"].toString() == QStringLiteral("ask")) handleAsk(client, request);
        else sendError(client, request["id"], QStringLiteral("未知命令"));
    }
    if (bad) client->abort();
}

void AiServer::handleAsk(QTcpSocket *client, const QJsonObject &request) {
    const QJsonValue id = request["id"];
    const QString question = request["question"].toString().trimmed();
    if (question.isEmpty()) {
        sendError(client, id, QStringLiteral("问题不能为空"));
        return;
    }
    // UI 传入的配置仅用于本次请求；未填写时才回退到 AI 端启动时的环境变量。
    const QString apiKey = request["api_key"].toString().isEmpty()
        ? m_apiKey : request["api_key"].toString();
    QString baseUrl = request["base_url"].toString().trimmed();
    if (baseUrl.isEmpty()) baseUrl = m_baseUrl;
    while (baseUrl.endsWith('/')) baseUrl.chop(1);
    const QString model = request["model"].toString().trimmed().isEmpty()
        ? m_model : request["model"].toString().trimmed();
    if (apiKey.isEmpty()) {
        sendError(client, id, QStringLiteral("请在 UI 的 AI 页面填写 API Key，或设置 NETBAR_AI_API_KEY"));
        return;
    }
    const QUrl endpoint(baseUrl + QStringLiteral("/chat/completions"));
    const bool loopback = endpoint.host().compare(QStringLiteral("localhost"), Qt::CaseInsensitive) == 0
        || endpoint.host() == QStringLiteral("127.0.0.1") || endpoint.host() == QStringLiteral("::1");
    const bool validScheme = endpoint.scheme() == QStringLiteral("https")
        || (endpoint.scheme() == QStringLiteral("http") && loopback);
    if (!endpoint.isValid() || endpoint.host().isEmpty() || !validScheme
        || endpoint.hasQuery() || endpoint.hasFragment() || !endpoint.userInfo().isEmpty()) {
        sendError(client, id, QStringLiteral("Base URL 无效；远程接口必须使用 HTTPS，且不能包含查询参数或用户信息"));
        return;
    }

    const QString report = QString::fromUtf8(QJsonDocument(request["report"].toObject())
        .toJson(QJsonDocument::Compact));
    const QJsonArray messages{
        QJsonObject{{"role", "system"}, {"content",
            QStringLiteral("你是网吧经营分析助手。根据用户提供的营业报表回答，数据不足时明确说明，不要编造数字。"
                           "金额字段以分为单位，时长字段以秒为单位；回答使用简洁的中文。")}},
        QJsonObject{{"role", "user"}, {"content",
            QStringLiteral("问题：%1\n\n营业报表 JSON：%2").arg(question, report)}}
    };
    const QJsonObject body{{"model", model}, {"messages", messages}, {"temperature", 0.2}, {"stream", false}};

    QNetworkRequest networkRequest(endpoint);
    networkRequest.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    networkRequest.setRawHeader("Authorization", QByteArray("Bearer ") + apiKey.toUtf8());
    QNetworkReply *reply = m_network.post(networkRequest, QJsonDocument(body).toJson(QJsonDocument::Compact));
    QPointer<QTcpSocket> guardedClient(client);

    QTimer::singleShot(110000, reply, [reply] {
        if (reply->isRunning()) reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, guardedClient, id, apiKey] {
        const QByteArray raw = reply->readAll();
        const QJsonDocument document = QJsonDocument::fromJson(raw);
        const QJsonObject response = document.object();
        QString error;

        if (reply->error() != QNetworkReply::NoError) {
            error = response["error"].toObject()["message"].toString();
            if (error.isEmpty()) error = reply->errorString();
        } else if (!document.isObject()) {
            error = QStringLiteral("大模型 API 返回了无效 JSON");
        } else {
            const QJsonObject message = response["choices"].toArray().first().toObject()["message"].toObject();
            QString answer = message["content"].toString();
            if (answer.isEmpty() && message["content"].isArray()) {
                for (const auto &part : message["content"].toArray())
                    answer += part.toObject()["text"].toString();
            }
            if (!answer.isEmpty() && guardedClient && m_buffers.contains(guardedClient)) {
                Protocol::send(guardedClient, QJsonObject{{"ok", true},
                    {"data", QJsonObject{{"answer", answer}}}, {"id", id}});
                reply->deleteLater();
                return;
            }
            error = QStringLiteral("大模型 API 未返回有效回答");
        }

        // 上游错误信息也不允许回显密钥；原始响应和请求头均不写日志。
        if (!apiKey.isEmpty()) error.replace(apiKey, QStringLiteral("***"));
        if (guardedClient) sendError(guardedClient, id, QStringLiteral("AI 请求失败：%1").arg(error));
        reply->deleteLater();
    });
}
