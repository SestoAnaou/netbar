#pragma once
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QMainWindow>
#include "network/apiclient.h"
#include <functional>

class FloorPlanWidget;
class MachineCard;
class QComboBox;
class QDateEdit;
class QDoubleSpinBox;
class QFrame;
class QGridLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QStackedWidget;
class QTableWidget;
class QTextBrowser;
class QTextEdit;
class QTimer;
class QToolButton;
class QChart;
class QChartView;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

private:
    using Callback = std::function<void(const QJsonObject &)>;

    void buildLogin();
    void enterApp();
    void recoverTopups();
    void showHistory(bool logs=false);
    void showReceipt(QJsonObject data, const QString &method, bool preview);
    QStackedWidget *m_shell=nullptr;
    QLabel *m_loginHint=nullptr;
    QComboBox *m_role=nullptr;
    QLineEdit *m_password=nullptr;
    QLineEdit *m_cashierPassword=nullptr;
    QPushButton *m_login=nullptr;
    QPushButton *m_logout=nullptr;
    QString m_actor;
    bool m_setup=false;
    bool m_checkingTopups=false;
    qint64 m_timeOffset=0;
    qint64 serverNow() const;
    QWidget *createPricingPage();
    void refreshPricing();
    void showRules();
    void editRule(int row);
    void saveRules(const QJsonObject &config);
    void updatePlans();
    void updateBonusPreview();
    QJsonObject m_rules;
    QTableWidget *m_rulesTable = nullptr;
    QComboBox *m_plan = nullptr;
    QComboBox *m_expiry = nullptr;
    QLabel *m_bonusPreview = nullptr;
    QLabel *m_creditSummary = nullptr;
    QLabel *m_ruleHint = nullptr;
    QList<QPushButton *> m_presets;
    QString m_ruleKey = "plans";
    void applyStyle();
    void buildUi();
    QWidget *createDashboardPage();
    QWidget *createMachinesPage();
    QWidget *createMembersPage();
    QWidget *createReportsPage();
    QWidget *createAiPage();
    QFrame *createStatCard(const QString &title, QLabel **value, const QString &accent);

    void connectToServer();
    void onConnected();
    void onDisconnected();
    void handleEvent(const QJsonObject &response);
    bool send(QJsonObject req, Callback callback = {});
    void refreshStatus();
    void notify(const QString &message, const QString &kind = QStringLiteral("info"));
    void showError(const QJsonObject &response);

    void refreshDashboard();
    void refreshMachines();
    void refreshMembers();
    void refreshReport();
    void updateDashboard(const QJsonObject &report);
    void updateDashboardStats();
    void updateMachineCards();
    void updateMemberTable();
    void updateReport();
    void updateElapsedTimes();

    QJsonObject selectedMachine() const;
    QJsonObject selectedMember() const;
    QJsonObject memberById(int id) const;
    QString machineUserName(const QJsonObject &machine) const;
    bool isLowBalance(const QJsonObject &machine) const;
    void selectMachine(int machineId);
    void updateMachinePanel();
    void updateMemberCombo();

    void startSession();
    void stopSession();
    void addMember();
    void rechargeSelectedMember();
    void rechargeMember(int memberId, qint64 amount);
    void exportReport();
    void askAi();
    void retryAi();
    void beginAiTyping(const QString &answer, int messageIndex);
    void advanceAiTyping();
    void finishAiTyping();
    void renderChat();

    void updateLineChart(QChartView *view, const QJsonArray &daily, const QString &title);
    void updateMachineChart(QChartView *view, const QJsonArray &machines, const QString &title);
    void updatePaymentChart(QChartView *view, const QJsonArray &payments, const QString &title);
    void replaceChart(QChartView *view, QChart *chart);

    static QString money(qint64 fen);
    static QString duration(qint64 seconds);
    static QString dateTime(qint64 seconds);

    ApiClient m_socket;
    QTimer *m_refreshTimer = nullptr;
    QTimer *m_clockTimer = nullptr;
    QTimer *m_dashboardTimer = nullptr;
    QTimer *m_noticeTimer = nullptr;

    QJsonArray m_machines;
    QJsonArray m_members;
    QJsonObject m_report;
    int m_selectedMachineId = 0;

    QListWidget *m_navigation = nullptr;
    QStackedWidget *m_pages = nullptr;
    QLabel *m_connectionLabel = nullptr;
    QLabel *m_aiConnectionLabel = nullptr;
    QLabel *m_staleLabel = nullptr;
    QLabel *m_noticeLabel = nullptr;

    QLabel *m_todayIncomeValue = nullptr;
    QLabel *m_comparison = nullptr;
    QLabel *m_machineCounts = nullptr;
    QLabel *m_memberStats[3]{};
    QLabel *m_reportStats[4]{};
    QTableWidget *m_recent = nullptr;
    QListWidget *m_alerts = nullptr;
    QList<QPushButton *> m_tiles;
    QWidget *m_drawer = nullptr;
    QWidget *m_welcome = nullptr;
    QHash<int, MachineCard *> m_gridCards;
    void updateMemberCard();
    void openMachine(int id);
    QLabel *m_onlineValue = nullptr;
    QLabel *m_utilizationValue = nullptr;

    QLabel *m_dashboardUpdated = nullptr;
    QChartView *m_dashboardTrendChart = nullptr;
    QChartView *m_ranking = nullptr;

    FloorPlanWidget *m_floorPlan = nullptr;
    QHash<int, MachineCard *> m_machineCards;
    QLabel *m_machineAreaImage = nullptr;
    QLabel *m_machineTitle = nullptr;
    QLabel *m_machineStatus = nullptr;
    QLabel *m_machineArea = nullptr;
    QLabel *m_machineConfig = nullptr;
    QLabel *m_machineRate = nullptr;
    QLabel *m_machineUser = nullptr;
    QLabel *m_machineStart = nullptr;
    QLabel *m_countdown=nullptr;
    QLabel *m_machineDuration = nullptr;
    QLabel *m_machineFee = nullptr;
    QLabel *m_machineHint = nullptr;
    QLineEdit *m_memberSearch = nullptr;
    QComboBox *m_userCombo = nullptr;
    QComboBox *m_paymentCombo = nullptr;
    QPushButton *m_startButton = nullptr;
    QPushButton *m_stopButton = nullptr;
    QDoubleSpinBox *m_machineRechargeAmount = nullptr;
    QPushButton *m_machineRechargeButton = nullptr;

    QLineEdit *m_memberTableSearch = nullptr;
    QLineEdit *m_newMemberName = nullptr;
    QTableWidget *m_memberTable = nullptr;
    QWidget *m_memberEmptyState = nullptr;
    QLabel *m_selectedMemberLabel = nullptr;
    QDoubleSpinBox *m_memberRechargeAmount = nullptr;
    QPushButton *m_rechargeButton = nullptr;

    QComboBox *m_reportRangeCombo = nullptr;
    QDateEdit *m_fromDate = nullptr;
    QDateEdit *m_toDate = nullptr;
    QTableWidget *m_reportTable = nullptr;
    QWidget *m_reportEmpty = nullptr;
    QPushButton *m_exportButton = nullptr;
    QChartView *m_reportTrendChart = nullptr;
    QChartView *m_reportPaymentChart = nullptr;

    QLabel *m_aiStatusLabel = nullptr;
    QFrame *m_aiSettingsPanel = nullptr;
    QToolButton *m_aiSettingsButton = nullptr;
    QLineEdit *m_aiApiKey = nullptr;
    QLineEdit *m_aiBaseUrl = nullptr;
    QLineEdit *m_aiModel = nullptr;
    QLabel *m_aiKeyStatus = nullptr;
    QTextBrowser *m_chatBrowser = nullptr;
    QTextEdit *m_question = nullptr;
    QPushButton *m_aiButton = nullptr;
    QPushButton *m_retryButton = nullptr;
    QTimer *m_aiTypingTimer = nullptr;
    QList<QJsonObject> m_chatMessages;
    QString m_lastQuestion;
    QString m_aiFullAnswer;
    int m_aiTypingIndex = 0;
    int m_aiTypingMessageIndex = -1;
    bool m_aiRequestActive = false;
};
