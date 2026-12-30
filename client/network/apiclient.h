#pragma once
#include <QHash>
#include <QJsonObject>
#include <QTcpSocket>
#include <functional>

// 管理一条连接上的请求和回执。业务流水号独立于临时协议 ID。
class ApiClient final : public QTcpSocket {
    Q_OBJECT
public:
    using Callback=std::function<void(const QJsonObject &)>;
    ApiClient();
    bool request(QJsonObject message, Callback callback);
signals:
    void eventReceived(const QJsonObject &message);
private:
    void receive();
    QByteArray m_buffer;
    quint64 m_nextId=1;
    QHash<QString,Callback> m_pending;
};
