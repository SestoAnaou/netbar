#pragma once
#include "billing.h"
#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

class Server : public QObject {
    Q_OBJECT
public:
    Server(Billing *billing, QObject *parent = nullptr);
    bool listen(quint16 port);
    void connectToAi(const QString &host, quint16 port);

private:
    struct PendingAi {
        QTcpSocket *client = nullptr;
        QJsonValue id;
    };

    void onConnect();
    void onRead(QTcpSocket *s);
    void onAiRead();
    void ensureAiConnection();
    void failPendingAi(const QString &error);

    QTcpServer m_server;
    Billing *m_billing;
    QHash<QTcpSocket *, QString> m_actors;
    QHash<QTcpSocket *, QByteArray> m_buffers;

    QTcpSocket m_ai;
    QByteArray m_aiBuffer;
    QHash<QString, PendingAi> m_pendingAi;
    QTimer m_aiReconnect;
    QString m_aiHost;
    quint16 m_aiPort = 0;
};
