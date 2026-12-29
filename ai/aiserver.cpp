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
    m_baseUrl = qEnvironmentVariable("NETBAR_AI_BASE_URL", QStringLiteral("https://api.openai.com/v1"));
    while (m_baseUrl.endsWith('/')) m_baseUrl.chop(1);
    m_apiKey = qEnvironmentVariable("NETBAR_AI_API_KEY");
    m_model = qEnvironmentVariable("NETBAR_AI_MODEL", QStringLiteral("gpt-4o-mini"));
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
    if (m_apiKey.isEmpty()) {
        sendError(client, id, QStringLiteral("AI 端未设置 NETBAR_AI_API_KEY"));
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
    const QJsonObject body{{"model", m_model}, {"messages", messages}, {"temperature", 0.2}};

    QNetworkRequest networkRequest(QUrl(m_baseUrl + QStringLiteral("/chat/completions")));
    networkRequest.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    networkRequest.setRawHeader("Authorization", QByteArray("Bearer ") + m_apiKey.toUtf8());
    QNetworkReply *reply = m_network.post(networkRequest, QJsonDocument(body).toJson(QJsonDocument::Compact));
    QPointer<QTcpSocket> guardedClient(client);

    QTimer::singleShot(110000, reply, [reply] {
        if (reply->isRunning()) reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, guardedClient, id] {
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

        if (guardedClient) sendError(guardedClient, id, QStringLiteral("AI 请求失败：%1").arg(error));
        reply->deleteLater();
    });
}
