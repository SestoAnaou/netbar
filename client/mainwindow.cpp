#include "mainwindow.h"
#include "widgets/components.h"
#include "theme.h"
using namespace UiParts;

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    applyStyle();
    buildUi();
    m_aiTypingTimer = new QTimer(this);
    m_aiTypingTimer->setInterval(24);
    connect(m_aiTypingTimer, &QTimer::timeout, this, &MainWindow::advanceAiTyping);

    connect(&m_socket, &ApiClient::eventReceived, this, &MainWindow::handleEvent);
    connect(&m_socket, &QTcpSocket::connected, this, &MainWindow::onConnected);
    connect(&m_socket, &QTcpSocket::disconnected, this, &MainWindow::onDisconnected);

    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setInterval(5000);
    connect(m_refreshTimer, &QTimer::timeout, this, [this] {
        refreshStatus();
        refreshMembers();
        refreshMachines();
    });
    m_clockTimer = new QTimer(this);
    m_clockTimer->setInterval(1000);
    connect(m_clockTimer, &QTimer::timeout, this, &MainWindow::updateElapsedTimes);

    m_dashboardTimer = new QTimer(this);
    m_dashboardTimer->setInterval(30000);
    connect(m_dashboardTimer, &QTimer::timeout, this, &MainWindow::refreshDashboard);
    m_noticeTimer = new QTimer(this);
    m_noticeTimer->setSingleShot(true);
    connect(m_noticeTimer, &QTimer::timeout, m_noticeLabel, &QLabel::hide);
    // 连接失败时不会发出 disconnected，因此按状态变化安排重连
    connect(&m_socket, &QTcpSocket::stateChanged, this, [this](QAbstractSocket::SocketState state) {
        if (state == QAbstractSocket::UnconnectedState)
            QTimer::singleShot(2000, this, &MainWindow::connectToServer);
    });
    connectToServer();
}

void MainWindow::buildUi() {
    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("central"));
    auto *mainLayout = new QHBoxLayout(central);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    auto *sideBar = new QFrame(central);
    sideBar->setObjectName(QStringLiteral("sideBar"));
    sideBar->setFixedWidth(195);
    auto *sideLayout = new QVBoxLayout(sideBar);
    sideLayout->setContentsMargins(12, 20, 12, 16);
    auto *brandRow = new QHBoxLayout;
    auto *brandIcon = new QLabel(sideBar);
    brandIcon->setObjectName(QStringLiteral("brandIcon"));
    brandIcon->setFixedSize(48, 48);
    brandIcon->setAlignment(Qt::AlignCenter);
    brandIcon->setPixmap(QPixmap(QStringLiteral(":/netbar/images/logo.png")).scaled(36, 36,
        Qt::KeepAspectRatio, Qt::SmoothTransformation));
    auto *logo = new QLabel(QStringLiteral("NetBar"), sideBar);
    logo->setObjectName(QStringLiteral("logo"));
    brandRow->addWidget(brandIcon);
    brandRow->addWidget(logo);
    brandRow->addStretch();
    auto *logoSubtitle = new QLabel(QStringLiteral("网吧计时计费系统"), sideBar);
    logoSubtitle->setObjectName(QStringLiteral("logoSubtitle"));
    sideLayout->addLayout(brandRow);
    sideLayout->addWidget(logoSubtitle);

    m_navigation = new QListWidget(sideBar);
    m_navigation->setObjectName(QStringLiteral("navigation"));
    m_navigation->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_navigation->setIconSize(QSize(23, 23));
    const QStringList items{"营业总览","机位管理","会员管理","营业报表","AI 助手","运营管理"};
    for (int i=0; i<items.size(); ++i) {
        auto *entry = new QListWidgetItem(lineIcon(i), "  "+items[i], m_navigation);
        entry->setSizeHint(QSize(entry->sizeHint().width(), 48));
    }
    sideLayout->addWidget(m_navigation, 1);
    m_connectionLabel = new QLabel(QStringLiteral("● 服务端连接中"), sideBar);
    m_connectionLabel->setObjectName(QStringLiteral("connectionLabel"));
    m_connectionLabel->setProperty("state", "connecting");
    m_connectionLabel->setWordWrap(true);
    m_aiConnectionLabel = new QLabel(QStringLiteral("● AI 状态未知"), sideBar);
    m_aiConnectionLabel->setObjectName(QStringLiteral("aiConnectionLabel"));
    m_aiConnectionLabel->setWordWrap(true);
    sideLayout->addWidget(m_connectionLabel);
    sideLayout->addWidget(m_aiConnectionLabel);
    m_logout=new QPushButton("退出登录");
    connect(m_logout,&QPushButton::clicked,this,[this]{ m_socket.disconnectFromHost(); });
    sideLayout->addWidget(m_logout);
    auto *collapse = new QPushButton("‹   收起导航");
    collapse->setCheckable(true);
    sideLayout->addWidget(collapse);
    connect(collapse, &QPushButton::toggled, this, [=](bool compact) {
        sideBar->setFixedWidth(compact ? 84 : 195);
        m_logout->setText(compact ? "退出" : (m_actor=="admin" ? "管理员 · 退出" : "收银员 · 退出"));
        collapse->setText(compact ? "›" : "‹   收起导航");
        for (auto *label : {logo, logoSubtitle, m_connectionLabel, m_aiConnectionLabel})
            label->setVisible(!compact);
        for (int i = 0; i < items.size(); ++i) {
            auto *entry = m_navigation->item(i);
            entry->setToolTip(items[i]);
            entry->setText(compact ? QString() : "  "+items[i]);
        }
    });
    mainLayout->addWidget(sideBar);

    auto *content = new QFrame(central);
    content->setObjectName(QStringLiteral("contentArea"));
    auto *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);
    m_noticeLabel = new QLabel(content);
    m_noticeLabel->setObjectName(QStringLiteral("noticeLabel"));
    m_noticeLabel->setWordWrap(true);
    m_noticeLabel->hide();
    m_staleLabel = new QLabel(QStringLiteral("服务端连接已中断，当前展示的是最后一次成功获取的数据。"), content);
    m_staleLabel->setObjectName(QStringLiteral("staleLabel"));
    m_staleLabel->hide();
    m_noticeLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    contentLayout->addWidget(m_staleLabel);
    m_pages = new QStackedWidget(content);
    m_pages->addWidget(createDashboardPage());
    m_pages->addWidget(createMachinesPage());
    m_pages->addWidget(createMembersPage());
    m_pages->addWidget(createReportsPage());
    m_pages->addWidget(createAiPage());
    m_pages->addWidget(createPricingPage());
    for (auto *button : central->findChildren<QPushButton *>()) button->setCursor(Qt::PointingHandCursor);
    contentLayout->addWidget(m_pages, 1);
    mainLayout->addWidget(content, 1);

    connect(m_navigation, &QListWidget::currentRowChanged, this, [this](int row) {
        m_pages->setCurrentIndex(row);
        if (row==3 && m_socket.state()==QTcpSocket::ConnectedState) refreshReport();
        // 页面切换 200ms 淡入；结束后移除透明度特效，避免平面图长期走离屏渲染。
        QWidget *page = m_pages->widget(row);
        auto *effect = new QGraphicsOpacityEffect(page);
        page->setGraphicsEffect(effect);
        auto *fade = new QPropertyAnimation(effect, "opacity", page);
        fade->setDuration(200);
        fade->setStartValue(0.0);
        fade->setEndValue(1.0);
        fade->setEasingCurve(QEasingCurve::OutCubic);
        connect(fade, &QPropertyAnimation::finished, page, [page] { page->setGraphicsEffect(nullptr); });
        fade->start(QAbstractAnimation::DeleteWhenStopped);
    });
    m_navigation->setCurrentRow(0);
    buildLogin();
    m_shell->addWidget(central);
    setCentralWidget(m_shell);
    setWindowTitle(QStringLiteral("NetBar · 网吧计时计费系统"));
}

void MainWindow::notify(const QString &message, const QString &kind) {
    m_noticeLabel->setTextFormat(Qt::PlainText);
    m_noticeLabel->setText(message);
    m_noticeLabel->setProperty("kind", kind);
    m_noticeLabel->style()->unpolish(m_noticeLabel);
    m_noticeLabel->style()->polish(m_noticeLabel);
    m_noticeLabel->setMaximumWidth(460);
    m_noticeLabel->adjustSize();
    m_noticeLabel->move(qMax(0,m_noticeLabel->parentWidget()->width()-m_noticeLabel->width()-22),76);
    m_noticeLabel->raise();
    m_noticeLabel->show();
    if (m_noticeTimer) m_noticeTimer->start(6500);
}

void MainWindow::showError(const QJsonObject &response) {
    notify(response["error"].toString(QStringLiteral("操作失败，请稍后重试")), QStringLiteral("error"));
}

QString MainWindow::money(qint64 fen) {
    return QStringLiteral("%1.%2").arg(fen / 100).arg(fen % 100, 2, 10, QChar('0'));
}

QString MainWindow::duration(qint64 seconds) {
    if (seconds < 0) seconds = 0;
    return QStringLiteral("%1:%2:%3").arg(seconds / 3600, 2, 10, QChar('0'))
        .arg(seconds % 3600 / 60, 2, 10, QChar('0')).arg(seconds % 60, 2, 10, QChar('0'));
}

QString MainWindow::dateTime(qint64 seconds) {
    return QDateTime::fromSecsSinceEpoch(seconds).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

