#include "server.h"
#include "protocol.h"
#include <QDateTime>
#include <QUuid>

Server::Server(Billing *billing, QObject *parent) : QObject(parent), m_billing(billing) {
    connect(&m_server, &QTcpServer::newConnection, this, &Server::onConnect);
    connect(billing, &Billing::event, this, [this](const QJsonObject &msg) {
        for (auto *s : m_actors.keys()) Protocol::send(s, msg);
    });

    connect(&m_ai, &QTcpSocket::readyRead, this, &Server::onAiRead);
    connect(&m_ai, &QTcpSocket::connected, this, [] { qInfo() << "已连接 AI 端"; });
    connect(&m_ai, &QTcpSocket::disconnected, this, [this] {
        failPendingAi("与 AI 端的连接已断开");
    });
    m_aiReconnect.setInterval(2000);
    connect(&m_aiReconnect, &QTimer::timeout, this, &Server::ensureAiConnection);
}

bool Server::listen(quint16 port) {
    // 本机收银工作站
    return m_server.listen(QHostAddress::LocalHost, port);
}

void Server::connectToAi(const QString &host, quint16 port) {
    m_aiHost = host;
    m_aiPort = port;
    ensureAiConnection();
    m_aiReconnect.start();
}

void Server::ensureAiConnection() {
    if (!m_aiHost.isEmpty() && m_ai.state() == QAbstractSocket::UnconnectedState) {
        m_ai.connectToHost(m_aiHost, m_aiPort);
    }
}

void Server::failPendingAi(const QString &error) {
    const auto pending = m_pendingAi;
    m_pendingAi.clear();
    for (const auto &p : pending) {
        if (p.client && m_buffers.contains(p.client)) {
            Protocol::send(p.client, QJsonObject{{"ok", false}, {"error", error}, {"id", p.id}});
        }
    }
}

void Server::onConnect() {
    while (QTcpSocket *s = m_server.nextPendingConnection()) {
        m_buffers[s] = {};
        connect(s, &QTcpSocket::readyRead, this, [this, s] { onRead(s); });
        connect(s, &QTcpSocket::disconnected, this, [this, s] {
            if (m_actors.contains(s)) m_billing->audit(m_actors.take(s),"退出","连接关闭");
            m_buffers.remove(s);
            for (auto it = m_pendingAi.begin(); it != m_pendingAi.end();) {
                if (it->client == s) it = m_pendingAi.erase(it);
                else ++it;
            }
            s->deleteLater();
        });
    }
}

void Server::onRead(QTcpSocket *s) {
    QByteArray &buf = m_buffers[s];
    buf += s->readAll();
    QJsonObject req;
    bool bad = false;
    while (Protocol::take(buf, req, bad)) {   // 处理粘包
        const auto cmd=req["cmd"].toString();
        if (!m_actors.contains(s)) {
            QJsonObject reply;
            if (cmd=="hello") {
                reply={{"ok",true},{"data",QJsonObject{{"setup",m_billing->needsSetup()}}}};
            } else if (cmd=="login" || cmd=="setup") {
                reply=m_billing->authenticate(req);
                if (reply["ok"].toBool()) m_actors.insert(s,reply["data"].toString());
            } else reply={{"ok",false},{"error","请先登录"}};
            reply["id"]=req["id"];
            Protocol::send(s,reply);
            continue;
        }
        if (req["cmd"].toString() == "status") {
            Protocol::send(s, QJsonObject{{"ok", true}, {"data", QJsonObject{
                {"ai_connected", m_ai.state() == QAbstractSocket::ConnectedState},
                {"server_time", QDateTime::currentSecsSinceEpoch()}
            }}, {"id", req["id"]}});
            continue;
        }
        if (req["cmd"].toString() == "ask_ai") {
            const QString question = req["question"].toString().trimmed();
            if (question.isEmpty()) {
                Protocol::send(s, QJsonObject{{"ok", false}, {"error", "问题不能为空"}, {"id", req["id"]}});
                continue;
            }
            if (m_ai.state() != QAbstractSocket::ConnectedState) {
                ensureAiConnection();
                Protocol::send(s, QJsonObject{{"ok", false}, {"error", "AI 端尚未连接，请稍后重试"}, {"id", req["id"]}});
                continue;
            }

            QJsonObject reportReq{{"cmd", "report"}};
            if (req.contains("from")) reportReq["from"] = req["from"];
            if (req.contains("to")) reportReq["to"] = req["to"];
            const QJsonObject report = m_billing->handle(reportReq,m_actors.value(s));
            const QString aiId = QUuid::createUuid().toString(QUuid::WithoutBraces);
            m_pendingAi[aiId] = {s, req["id"]};
            QJsonObject aiRequest{
                {"id", aiId}, {"cmd", "ask"}, {"question", question}, {"report", report["data"]}
            };
            // 临时密钥只透传到 AI 端，不写入数据库、配置或日志；空字段由 AI 端回退到环境变量。
            for (const QString &key : {QStringLiteral("api_key"), QStringLiteral("base_url"), QStringLiteral("model")}) {
                if (req.contains(key)) aiRequest[key] = req[key];
            }
            Protocol::send(&m_ai, aiRequest);
            QTimer::singleShot(120000, this, [this, aiId] {
                auto it = m_pendingAi.find(aiId);
                if (it == m_pendingAi.end()) return;
                const PendingAi p = it.value();
                m_pendingAi.erase(it);
                if (p.client && m_buffers.contains(p.client)) {
                    Protocol::send(p.client, QJsonObject{{"ok", false}, {"error", "AI 请求超时"}, {"id", p.id}});
                }
            });
            continue;
        }

        QJsonObject res = m_billing->handle(req,m_actors.value(s));
        res["id"] = req["id"];
        Protocol::send(s, res);
    }
    if (bad) s->abort();
}

void Server::onAiRead() {
    m_aiBuffer += m_ai.readAll();
    QJsonObject res;
    bool bad = false;
    while (Protocol::take(m_aiBuffer, res, bad)) {
        auto it = m_pendingAi.find(res["id"].toString());
        if (it == m_pendingAi.end()) continue;
        const PendingAi p = it.value();
        m_pendingAi.erase(it);
        res["id"] = p.id;
        if (p.client && m_buffers.contains(p.client)) Protocol::send(p.client, res);
    }
    if (bad) m_ai.abort();
}
