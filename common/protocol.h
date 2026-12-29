#pragma once
// 三端共用协议：4字节大端长度 + JSON
#include <QDataStream>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpSocket>
#include <QtEndian>

namespace Protocol {
constexpr quint32 MaxFrame = 1024 * 1024;

inline void send(QTcpSocket *s, const QJsonObject &obj) {
    const QByteArray body = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    char head[4];
    qToBigEndian<quint32>(body.size(), head);
    s->write(head, 4);
    s->write(body);
}

// 从缓冲区取出一个完整包；数据不够返回 false，长度非法时 bad=true
inline bool take(QByteArray &buf, QJsonObject &out, bool &bad) {
    bad = false;
    if (buf.size() < 4) return false;
    const quint32 len = qFromBigEndian<quint32>(buf.constData());
    if (len > MaxFrame) { bad = true; return false; }
    if (buf.size() < 4 + int(len)) return false;
    out = QJsonDocument::fromJson(buf.mid(4, len)).object();
    buf.remove(0, 4 + len);
    return true;
}
}
