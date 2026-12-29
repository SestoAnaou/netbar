#include "floorplanwidget.h"
#include <QGraphicsProxyWidget>
#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QGraphicsTextItem>
#include <QPainter>
#include <QResizeEvent>
#include <QScrollBar>
#include <QTimer>
#include <QWheelEvent>

FloorPlanWidget::FloorPlanWidget(QWidget *parent) : QGraphicsView(parent) {
    auto *scene = new QGraphicsScene(this);
    scene->setSceneRect(0, 0, 1200, 760);
    setScene(scene);
    setObjectName(QStringLiteral("floorPlan"));
    setFrameShape(QFrame::NoFrame);
    setBackgroundBrush(QColor(QStringLiteral("#E9EEF5")));
    setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
    setTransformationAnchor(QGraphicsView::AnchorViewCenter);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setMinimumSize(620, 500);
    buildScene();
    QTimer::singleShot(0, this, &FloorPlanWidget::resetZoom);
}

void FloorPlanWidget::buildScene() {
    auto *scene = this->scene();
    auto addRoom = [scene](const QRectF &rect, const QString &title, const QString &subtitle,
                           const QColor &fill, const QColor &border) {
        auto *room = scene->addRect(rect, QPen(border, 2), QBrush(fill));
        room->setZValue(-3);
        auto *titleItem = scene->addText(title);
        titleItem->setDefaultTextColor(QColor(QStringLiteral("#263248")));
        titleItem->setFont(QFont(QString(), 13, QFont::Bold));
        titleItem->setPos(rect.left() + 14, rect.top() + 10);
        titleItem->setZValue(-2);
        if (!subtitle.isEmpty()) {
            auto *subtitleItem = scene->addText(subtitle);
            subtitleItem->setDefaultTextColor(QColor(QStringLiteral("#718096")));
            subtitleItem->setFont(QFont(QString(), 9));
            subtitleItem->setPos(rect.left() + 14, rect.top() + 40);
            subtitleItem->setZValue(-2);
        }
    };
    auto addCorridor = [scene](const QRectF &rect, const QString &text) {
        auto *corridor = scene->addRect(rect, QPen(QColor(QStringLiteral("#C8D2E0")), 2, Qt::DashLine),
                                        QBrush(QColor(QStringLiteral("#F7F9FC"))));
        corridor->setZValue(-4);
        auto *label = scene->addText(text);
        label->setDefaultTextColor(QColor(QStringLiteral("#93A1B4")));
        label->setFont(QFont(QString(), 11, QFont::Bold));
        const QRectF bounds = label->boundingRect();
        label->setPos(rect.center().x() - bounds.width() / 2, rect.center().y() - bounds.height() / 2);
        label->setZValue(-2);
    };

    addRoom(QRectF(220, 25, 660, 610), QStringLiteral("大厅 · 公共上机区"),
        QStringLiteral("1—4 号标准配置  /  5—8 号电竞配置"), QColor("#FFFFFF"), QColor("#B8C8DE"));
    addRoom(QRectF(910, 25, 260, 230), QStringLiteral("包间 A"), QStringLiteral("双人包间 · RTX 4070"),
        QColor("#F3EEFF"), QColor("#C9B8E8"));
    addRoom(QRectF(910, 275, 260, 230), QStringLiteral("包间 B"), QStringLiteral("高配双人包间 · 4070 Super"),
        QColor("#EEF5FF"), QColor("#B7C9ED"));
    addRoom(QRectF(25, 25, 165, 160), QStringLiteral("卫生间"), QStringLiteral("洗手间 / 清洁用品"),
        QColor("#F2F7F8"), QColor("#BCD1D5"));
    addRoom(QRectF(25, 210, 165, 145), QStringLiteral("储物间"), QStringLiteral("设备与耗材"),
        QColor("#F5F3EF"), QColor("#D4CABB"));
    addRoom(QRectF(25, 380, 165, 250), QStringLiteral("休息区"), QStringLiteral("沙发 / 饮水 / 等候"),
        QColor("#EFF8F2"), QColor("#BCD8C5"));
    addRoom(QRectF(910, 530, 260, 95), QStringLiteral("收银台"), QStringLiteral("办理会员 / 充值 / 结算"),
        QColor("#FFF7E9"), QColor("#E3C995"));
    addRoom(QRectF(590, 655, 270, 75), QStringLiteral("大门"), QStringLiteral("入口 / 出口"),
        QColor("#EAF8F0"), QColor("#9CCDB0"));

    auto addFacilityIcon = [scene](const QString &path, const QPointF &center, int size) {
        auto *item = scene->addPixmap(QPixmap(path).scaled(size, size, Qt::KeepAspectRatio,
            Qt::SmoothTransformation));
        item->setOffset(center.x() - item->pixmap().width() / 2.0,
                        center.y() - item->pixmap().height() / 2.0);
        item->setZValue(-1);
    };
    addFacilityIcon(QStringLiteral(":/netbar/images/toilet.png"), QPointF(108, 112), 80);
    addFacilityIcon(QStringLiteral(":/netbar/images/storage.png"), QPointF(108, 278), 76);
    addFacilityIcon(QStringLiteral(":/netbar/images/lounge.png"), QPointF(108, 500), 102);
    addFacilityIcon(QStringLiteral(":/netbar/images/hall.png"), QPointF(840, 58), 46);
    addFacilityIcon(QStringLiteral(":/netbar/images/private_room.png"), QPointF(1135, 65), 42);
    addFacilityIcon(QStringLiteral(":/netbar/images/private_room.png"), QPointF(1135, 315), 42);
    addFacilityIcon(QStringLiteral(":/netbar/images/cashier.png"), QPointF(1040, 580), 62);
    addFacilityIcon(QStringLiteral(":/netbar/images/entrance.png"), QPointF(725, 700), 52);

    addCorridor(QRectF(235, 265, 630, 115), QStringLiteral("中央走道  ·  连接大厅、包间与卫生间"));
    addCorridor(QRectF(610, 585, 230, 60), QStringLiteral("入口走道"));
    scene->addLine(QLineF(860, 692, 910, 610), QPen(QColor("#A9B8CA"), 2, Qt::DashLine))->setZValue(-1);
}

QRectF FloorPlanWidget::machineRect(int machineId) const {
    if (machineId >= 1 && machineId <= 4)
        return QRectF(250 + (machineId - 1) * 155, 90, 140, 130);
    if (machineId >= 5 && machineId <= 8)
        return QRectF(250 + (machineId - 5) * 155, 425, 140, 130);
    if (machineId == 9 || machineId == 10)
        return QRectF(930 + (machineId - 9) * 110, 105, 100, 120);
    if (machineId == 11 || machineId == 12)
        return QRectF(930 + (machineId - 11) * 110, 355, 100, 120);
    return QRectF();
}

void FloorPlanWidget::addMachineCard(int machineId, QWidget *card) {
    const QRectF rect = machineRect(machineId);
    if (!rect.isValid()) { card->deleteLater(); return; }
    QGraphicsProxyWidget *proxy = m_machineItems.value(machineId, nullptr);
    if (!proxy) {
        proxy = scene()->addWidget(card);
        m_machineItems[machineId] = proxy;
    }
    // QGraphicsWidget 的几何坐标同时确定场景位置和大小，避免代理控件回落到 (0,0)。
    proxy->setGeometry(rect);
    Q_ASSERT(proxy->pos() == rect.topLeft());
    proxy->setZValue(5);
}

void FloorPlanWidget::removeMachineCard(int machineId) {
    QGraphicsProxyWidget *proxy = m_machineItems.take(machineId);
    if (!proxy) return;
    scene()->removeItem(proxy);
    delete proxy;
}

void FloorPlanWidget::applyZoom(qreal factor) {
    const qreal nextScale = transform().m11() * factor;
    if (nextScale < 0.25 || nextScale > 4.0) return;
    m_userZoomed = true;
    scale(factor, factor);
    setDragMode(QGraphicsView::ScrollHandDrag);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    viewport()->update();
}

void FloorPlanWidget::zoomIn() {
    setTransformationAnchor(QGraphicsView::AnchorViewCenter);
    applyZoom(1.2);
}

void FloorPlanWidget::zoomOut() {
    setTransformationAnchor(QGraphicsView::AnchorViewCenter);
    applyZoom(1.0 / 1.2);
}

void FloorPlanWidget::resetZoom() {
    m_userZoomed = false;
    setDragMode(QGraphicsView::NoDrag);
    setTransformationAnchor(QGraphicsView::AnchorViewCenter);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    fitInView(scene()->sceneRect().adjusted(-12, -12, 12, 12), Qt::KeepAspectRatio);
    centerOn(scene()->sceneRect().center());
}

void FloorPlanWidget::wheelEvent(QWheelEvent *event) {
    if (event->angleDelta().y() == 0) {
        QGraphicsView::wheelEvent(event);
        return;
    }
    setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    applyZoom(event->angleDelta().y() > 0 ? 1.15 : 1.0 / 1.15);
    event->accept();
}

void FloorPlanWidget::resizeEvent(QResizeEvent *event) {
    QGraphicsView::resizeEvent(event);
    if (!m_userZoomed) resetZoom();
}
