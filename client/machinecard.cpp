#include "machinecard.h"
#include <QDateTime>
#include <QLabel>
#include <QMouseEvent>
#include <QProgressBar>
#include <QResizeEvent>
#include <QStyle>
#include <QVBoxLayout>

MachineCard::MachineCard(QWidget *parent) : QFrame(parent) {
    setObjectName(QStringLiteral("machineCard"));
    setProperty("status", "idle");
    setProperty("selected", false);
    setCursor(Qt::PointingHandCursor);
    setMinimumSize(90, 90);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(8);
    auto *top = new QHBoxLayout;
    m_title = new QLabel(this);
    m_title->setObjectName(QStringLiteral("cardTitle"));
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("cardStatus"));
    top->addWidget(m_title);
    top->addStretch();
    top->addWidget(m_status);
    layout->addLayout(top);

    m_user = new QLabel(this);
    m_user->setObjectName(QStringLiteral("cardSecondary"));
    layout->addWidget(m_user);
    m_time = new QLabel(this);
    m_time->setObjectName(QStringLiteral("cardSecondary"));
    layout->addWidget(m_time);
    m_fee = new QLabel(this);
    m_fee->setObjectName(QStringLiteral("cardFee"));
    layout->addWidget(m_fee);
    m_busy = new QProgressBar(this);
    m_busy->setObjectName(QStringLiteral("busyIndicator"));
    m_busy->setRange(0, 0);
    m_busy->setTextVisible(false);
    m_busy->setFixedHeight(4);
    layout->addWidget(m_busy);
}

void MachineCard::setData(const QJsonObject &machine, const QString &userName, bool lowBalance) {
    m_id = machine["id"].toInt();
    m_machine = machine;
    m_userName = userName;
    m_lowBalance = lowBalance;
    const bool active = machine["session_id"].isDouble();
    const qint64 elapsed = active ? QDateTime::currentSecsSinceEpoch() - machine["start_time"].toInteger() : 0;
    const qint64 hours = elapsed / 3600;
    const qint64 minutes = elapsed % 3600 / 60;
    const qint64 seconds = elapsed % 60;
    const qint64 fee = machine["fee"].toInteger();

    m_title->setText(m_compact ? QStringLiteral("%1号").arg(m_id) : QStringLiteral("%1 号机").arg(m_id));
    m_status->setText(lowBalance ? (m_compact ? QStringLiteral("预警") : QStringLiteral("余额不足"))
        : active ? (m_compact ? QStringLiteral("计费") : QStringLiteral("计费中")) : QStringLiteral("空闲"));
    m_user->setText(active ? (m_compact ? userName : QStringLiteral("用户：%1").arg(userName)) : QStringLiteral("等待上机"));
    m_time->setText(active ? QStringLiteral("已用 %1:%2:%3").arg(hours, 2, 10, QChar('0'))
        .arg(minutes, 2, 10, QChar('0')).arg(seconds, 2, 10, QChar('0')) : QStringLiteral("机位可用"));
    m_fee->setText(active ? QStringLiteral("%1 元").arg(fee / 100.0, 0, 'f', 2)
        : m_compact ? QStringLiteral("%1 元").arg(machine["unit_price"].toInteger() / 100.0, 0, 'f', 2)
                    : QStringLiteral("%1 元/单元").arg(machine["unit_price"].toInteger() / 100.0, 0, 'f', 2));
    setToolTip(QStringLiteral("%1\nCPU：%2\nGPU：%3\n内存：%4")
        .arg(machine["area"].toString(), machine["cpu"].toString(), machine["gpu"].toString(), machine["memory"].toString()));
    m_busy->setVisible(active);
    setProperty("status", lowBalance ? "warning" : active ? "active" : "idle");
    m_status->setProperty("status", lowBalance ? "warning" : active ? "active" : "idle");
    polish();
}

void MachineCard::setSelected(bool selected) {
    setProperty("selected", selected);
    polish();
}

void MachineCard::resizeEvent(QResizeEvent *event) {
    QFrame::resizeEvent(event);
    const bool compact = width() < 125;
    if (compact == m_compact) return;
    m_compact = compact;
    auto *box = qobject_cast<QVBoxLayout *>(layout());
    if (box) {
        box->setContentsMargins(compact ? 8 : 16, compact ? 10 : 14, compact ? 8 : 16, compact ? 10 : 14);
        box->setSpacing(compact ? 5 : 8);
    }
    setProperty("compact", compact);
    polish();
    if (!m_machine.isEmpty()) setData(m_machine, m_userName, m_lowBalance);
}

void MachineCard::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) emit clicked(m_id);
    QFrame::mousePressEvent(event);
}

void MachineCard::polish() {
    QWidget *widgets[] = {this, m_title, m_status, m_user, m_time, m_fee};
    for (QWidget *widget : widgets) {
        widget->style()->unpolish(widget);
        widget->style()->polish(widget);
        widget->update();
    }
}
