#include "apiclient.h"
#include "protocol.h"

ApiClient::ApiClient() {
    connect(this,&QTcpSocket::readyRead,this,&ApiClient::receive);
    connect(this,&QTcpSocket::disconnected,this,[this] {
        m_buffer.clear();
        m_pending.clear();
    });
}

bool ApiClient::request(QJsonObject req, Callback callback) {
    if (state()!=ConnectedState) return false;
    const QString id = QString::number(m_nextId++);
    req["id"] = id;
    if (callback) m_pending[id] = std::move(callback);
    Protocol::send(this, req);
    return true;
}

void ApiClient::receive() {
    m_buffer += readAll();
    QJsonObject response;
    bool bad = false;
    while (Protocol::take(m_buffer, response, bad)) {
        const QString id = response["id"].toString();
        if (id.isEmpty()) {
            emit eventReceived(response);
            continue;
        }
        auto it = m_pending.find(id);
        if (it == m_pending.end()) continue;
        Callback callback = std::move(it.value());
        m_pending.erase(it);
        if (callback) callback(response);
    }
    if (bad) abort();
}

