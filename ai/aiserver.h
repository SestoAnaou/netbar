#pragma once
#include <QHash>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QTcpServer>
#include <QTcpSocket>

class AiServer : public QObject {
    Q_OBJECT
public:
    explicit AiServer(QObject *parent = nullptr);
    bool listen(quint16 port);

private:
    void onConnect();
    void onRead(QTcpSocket *client);
    void handleAsk(QTcpSocket *client, const QJsonObject &request);
    void sendError(QTcpSocket *client, const QJsonValue &id, const QString &error);

    QTcpServer m_server;
    QHash<QTcpSocket *, QByteArray> m_buffers;
    QNetworkAccessManager m_network;
    QString m_baseUrl;
    QString m_apiKey;
    QString m_model;
};
