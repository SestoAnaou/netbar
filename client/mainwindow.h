#pragma once
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QMainWindow>
#include <QTcpSocket>
#include <functional>

class QDateEdit;
class QLabel;
class QPushButton;
class QTableWidget;
class QTextBrowser;
class QTextEdit;
class QTimer;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

private:
    using Callback = std::function<void(const QJsonObject &)>;

    void buildUi();
    void connectToServer();
    void onConnected();
    void onDisconnected();
    void onReadyRead();
    void send(QJsonObject req, Callback callback = {});

    void refreshMachines();
    void refreshMembers();
    void refreshReport();
    void updateMachineTable(const QJsonArray &machines);
    void updateMemberTable(const QJsonArray &members);
    void updateReportTable(const QJsonObject &report);
    void updateActionButtons();

    QJsonObject selectedMachine() const;
    QJsonObject selectedMember() const;
    void startSession();
    void stopSession();
    void addMember();
    void rechargeMember();
    void askAi();
    void showError(const QJsonObject &response);

    static QString money(qint64 fen);
    static QString duration(qint64 seconds);
    static QString dateTime(qint64 seconds);

    QTcpSocket m_socket;
    QByteArray m_buffer;
    quint64 m_nextId = 1;
    QHash<QString, Callback> m_pending;
    QTimer *m_refreshTimer = nullptr;

    QJsonArray m_machines;
    QJsonArray m_members;
    QLabel *m_connectionLabel = nullptr;
    QTableWidget *m_machineTable = nullptr;
    QTableWidget *m_memberTable = nullptr;
    QTableWidget *m_reportTable = nullptr;
    QPushButton *m_startButton = nullptr;
    QPushButton *m_stopButton = nullptr;
    QPushButton *m_rechargeButton = nullptr;
    QDateEdit *m_fromDate = nullptr;
    QDateEdit *m_toDate = nullptr;
    QTextEdit *m_question = nullptr;
    QTextBrowser *m_answer = nullptr;
    QPushButton *m_aiButton = nullptr;
};
