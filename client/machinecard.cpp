#include "machinecard.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QProgressBar>
#include <QResizeEvent>
#include <QSet>
#include <QStyle>
#include <QVBoxLayout>
#include <QVariantAnimation>

namespace {
QSet<MachineCard *> &cardRegistry() {
    static QSet<MachineCard *> registry;
    return registry;
}

QVariantAnimation *makeGlowAnimation(int duration, double peak) {
    auto *animation = new QVariantAnimation(qApp);
    animation->setDuration(duration);
    animation->setLoopCount(-1);
    animation->setEasingCurve(QEasingCurve::InOutSine);
    animation->setKeyValueAt(0.0, 0.25);
    animation->setKeyValueAt(0.5, peak);
    animation->setKeyValueAt(1.0, 0.25);
    return animation;
}
}

MachineCard::MachineCard(QWidget *parent) : QFrame(parent) {
    setObjectName(QStringLiteral("machineCard"));
    setProperty("status", "idle");
    setProperty("selected", false);
    setCursor(Qt::PointingHandCursor);
    setMinimumSize(90, 90);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    cardRegistry().insert(this);
    breathAnimation();
    blinkAnimation();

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

MachineCard::~MachineCard() {
    cardRegistry().remove(this);
}

QVariantAnimation *MachineCard::breathAnimation() {
    // 计费中呼吸灯：2.4s 周期，光晕透明度 25%–70%。
    static QVariantAnimation *animation = nullptr;
    if (!animation) {
        animation = makeGlowAnimation(2400, 0.70);
        QObject::connect(animation, &QVariantAnimation::valueChanged, qApp, [](const QVariant &) {
            for (MachineCard *card : cardRegistry())
                if (card->property("status").toString() == QLatin1String("active")) card->update();
        });
        animation->start();
    }
    return animation;
}

QVariantAnimation *MachineCard::blinkAnimation() {
    // 余额不足闪烁：1s 周期。
    static QVariantAnimation *animation = nullptr;
    if (!animation) {
        animation = makeGlowAnimation(1000, 0.75);
        QObject::connect(animation, &QVariantAnimation::valueChanged, qApp, [](const QVariant &) {
            for (MachineCard *card : cardRegistry())
                if (card->property("status").toString() == QLatin1String("warning")) card->update();
        });
        animation->start();
    }
    return animation;
}

void MachineCard::paintEvent(QPaintEvent *event) {
    QFrame::paintEvent(event);
    // 光晕直接画在卡片内侧边缘，比给每张卡挂 QGraphicsDropShadowEffect 更省资源，
    // 且在 QGraphicsProxyWidget 中不会触发离屏渲染问题。
    const QString status = property("status").toString();
    QColor glowColor;
    double alpha = 0.0;
    if (status == QLatin1String("active")) {
        glowColor = QColor(QStringLiteral("#38BDF8"));
        alpha = breathAnimation()->currentValue().toDouble();
    } else if (status == QLatin1String("warning")) {
        glowColor = QColor(QStringLiteral("#FB923C"));
        alpha = blinkAnimation()->currentValue().toDouble();
    } else if (m_hovered) {
        glowColor = QColor(QStringLiteral("#22D3EE"));
        alpha = 0.35;
    }
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(Qt::NoBrush);
    if (alpha > 0.0) {
        for (int ring = 0; ring < 3; ++ring) {
            QColor color = glowColor;
            color.setAlphaF(alpha * (0.38 - ring * 0.13));
            painter.setPen(QPen(color, 2));
            const qreal inset = 2.5 + ring * 2.2;
            painter.drawRoundedRect(QRectF(rect()).adjusted(inset, inset, -inset, -inset), 10, 10);
        }
    }
    if (m_hovered) {
        painter.setPen(QPen(QColor(255, 255, 255, 90), 1.5));
        painter.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 11, 11);
    }
}

void MachineCard::enterEvent(QEnterEvent *event) {
    m_hovered = true;
    update();
    emit hoverChanged(true);
    QFrame::enterEvent(event);
}

void MachineCard::leaveEvent(QEvent *event) {
    m_hovered = false;
    update();
    emit hoverChanged(false);
    QFrame::leaveEvent(event);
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
