#pragma once
#include <QFrame>
#include <QJsonObject>

class QLabel;
class QProgressBar;

class MachineCard : public QFrame {
    Q_OBJECT
public:
    explicit MachineCard(QWidget *parent = nullptr);
    void setData(const QJsonObject &machine, const QString &userName, bool lowBalance);
    void setSelected(bool selected);
    int machineId() const { return m_id; }

signals:
    void clicked(int machineId);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void polish();

    int m_id = 0;
    bool m_compact = false;
    bool m_lowBalance = false;
    QString m_userName;
    QJsonObject m_machine;
    QLabel *m_title = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_user = nullptr;
    QLabel *m_time = nullptr;
    QLabel *m_fee = nullptr;
    QProgressBar *m_busy = nullptr;
};
