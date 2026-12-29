#pragma once
#include <QGraphicsView>
#include <QHash>

class QGraphicsProxyWidget;

class FloorPlanWidget : public QGraphicsView {
public:
    explicit FloorPlanWidget(QWidget *parent = nullptr);
    void addMachineCard(int machineId, QWidget *card);
    void removeMachineCard(int machineId);
    void zoomIn();
    void zoomOut();
    void resetZoom();

protected:
    void resizeEvent(QResizeEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    void buildScene();
    void applyZoom(qreal factor);
    QRectF machineRect(int machineId) const;

    QHash<int, QGraphicsProxyWidget *> m_machineItems;
    bool m_userZoomed = false;
};
