#pragma once
#include <QFrame>
#include <QJsonObject>

class QLabel;
class QProgressBar;
class QVariantAnimation;

class MachineCard : public QFrame {
    Q_OBJECT
public:
    explicit MachineCard(QWidget *parent = nullptr);
    ~MachineCard() override;
    void setData(const QJsonObject &machine, const QString &userName, bool lowBalance, qint64 now);
    void setSelected(bool selected);
    QString countdown() const { return m_countdown; }
    int machineId() const { return m_id; }

signals:
    void clicked(int machineId);
    void hoverChanged(bool hovered);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    void polish();
    // 全局共享的闪烁动画，避免每张卡各挂一条动画或阴影特效。

    static QVariantAnimation *blinkAnimation();

    qint64 m_now=0;
    int m_id = 0;
    bool m_compact = false;
    bool m_lowBalance = false;
    bool m_hovered = false;
    QString m_countdown;
    QString m_userName;
    QJsonObject m_machine;
    QLabel *m_title = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_user = nullptr;
    QLabel *m_time = nullptr;
    QLabel *m_fee = nullptr;
    QProgressBar *m_busy = nullptr;
};