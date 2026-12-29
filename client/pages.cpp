#include "mainwindow.h"
#include "floorplanwidget.h"
#include "theme.h"
#include <QApplication>
#include <QDate>
#include <QScrollArea>
#include <QSizePolicy>
#include <QtCharts/QChartView>
#include <QtWidgets>

namespace {
// 主背景：深蓝黑对角渐变 + 青/紫两团径向光斑（QSS 不支持径向渐变，用 paintEvent 绘制）。
class GradientBackground : public QWidget {
public:
    using QWidget::QWidget;
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        QLinearGradient base(0, 0, width(), height());
        base.setColorAt(0, QColor(QStringLiteral("#0B1020")));
        base.setColorAt(1, QColor(QStringLiteral("#151A33")));
        painter.fillRect(rect(), base);
        QRadialGradient cyan(width() * 0.18, height() * 0.10, width() * 0.55);
        cyan.setColorAt(0, QColor(34, 211, 238, 38));
        cyan.setColorAt(1, QColor(34, 211, 238, 0));
        painter.fillRect(rect(), cyan);
        QRadialGradient purple(width() * 0.92, height() * 0.92, width() * 0.6);
        purple.setColorAt(0, QColor(139, 92, 246, 38));
        purple.setColorAt(1, QColor(139, 92, 246, 0));
        painter.fillRect(rect(), purple);
    }
};

// 统计卡：QSS 画不出渐变 border-top，在顶部 2px 手绘青→紫渐变线。
class StatCard : public QFrame {
public:
    using QFrame::QFrame;
protected:
    void paintEvent(QPaintEvent *event) override {
        QFrame::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QPainterPath clip;
        clip.addRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 15, 15);
        painter.setClipPath(clip);
        QLinearGradient line(0, 0, width(), 0);
        line.setColorAt(0, QColor(QStringLiteral("#22D3EE")));
        line.setColorAt(1, QColor(QStringLiteral("#6366F1")));
        painter.fillRect(QRectF(1, 1, width() - 2, 2), line);
    }
};

QWidget *pageHeader(const QString &title, const QString &subtitle, QWidget *parent) {
    auto *widget = new QWidget(parent);
    auto *layout = new QVBoxLayout(widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(5);
    auto *titleLabel = new QLabel(title, widget);
    titleLabel->setObjectName(QStringLiteral("pageTitle"));
    auto *subtitleLabel = new QLabel(subtitle, widget);
    subtitleLabel->setObjectName(QStringLiteral("pageSubtitle"));
    layout->addWidget(titleLabel);
    layout->addWidget(subtitleLabel);
    return widget;
}

QVBoxLayout *pageLayout(QWidget *page) {
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(28, 24, 28, 26);
    layout->setSpacing(16);
    return layout;
}

QChartView *createChartView(QWidget *parent) {
    auto *view = new QChartView(parent);
    view->setRenderHint(QPainter::Antialiasing);
    view->setMinimumHeight(300);
    view->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    view->setBackgroundBrush(Qt::transparent);
    view->setFrameShape(QFrame::NoFrame);
    // QGraphicsView 的 viewport 默认按调色板 Base 填白底，必须显式关掉才能透出玻璃卡片。
    view->viewport()->setAutoFillBackground(false);
    view->setStyleSheet(QStringLiteral("background: transparent;"));
    return view;
}

// 图表放进轻玻璃卡片，图表本身保持透明底。
QFrame *chartCard(QChartView *view, QWidget *parent) {
    auto *card = new QFrame(parent);
    card->setObjectName(QStringLiteral("card"));
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->addWidget(view);
    return card;
}

QFrame *separator(QWidget *parent) {
    auto *line = new QFrame(parent);
    line->setFrameShape(QFrame::HLine);
    line->setObjectName(QStringLiteral("separator"));
    return line;
}

QPixmap croppedPixmap(const QString &path, const QSize &size) {
    QPixmap source(path);
    if (source.isNull()) return {};
    QPixmap scaled = source.scaled(size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    const int x = qMax(0, (scaled.width() - size.width()) / 2);
    const int y = qMax(0, (scaled.height() - size.height()) / 2);
    return scaled.copy(x, y, size.width(), size.height());
}

QWidget *createEmptyState(const QString &image, const QString &title, const QString &subtitle, QWidget *parent) {
    auto *widget = new QWidget(parent);
    auto *layout = new QVBoxLayout(widget);
    layout->setContentsMargins(20, 20, 20, 20);
    layout->setSpacing(8);
    layout->setAlignment(Qt::AlignCenter);
    auto *icon = new QLabel(widget);
    icon->setPixmap(tintedPixmap(image, QColor(QStringLiteral("#8FA3C8")), QSize(170, 170)));
    icon->setAlignment(Qt::AlignCenter);
    auto *titleLabel = new QLabel(title, widget);
    titleLabel->setObjectName(QStringLiteral("emptyTitle"));
    titleLabel->setAlignment(Qt::AlignCenter);
    auto *subtitleLabel = new QLabel(subtitle, widget);
    subtitleLabel->setObjectName(QStringLiteral("emptyLabel"));
    subtitleLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(icon);
    layout->addWidget(titleLabel);
    layout->addWidget(subtitleLabel);
    return widget;
}
}

void MainWindow::applyStyle() {
    qApp->setStyleSheet(QStringLiteral(R"qss(
        QWidget { font-size: 14px; color: #F1F5F9; }
        QMainWindow, QWidget#central, QFrame#contentArea, QStackedWidget { background: transparent; }
        QFrame#sideBar { background: rgba(255,255,255,10); border: none; border-right: 1px solid rgba(255,255,255,18); }
        QLabel#logo { color: #F1F5F9; font-size: 25px; font-weight: 700; padding: 4px 0 0 0; }
        QLabel#logoSubtitle { color: #94A3B8; font-size: 12px; padding: 0 8px 20px 8px; }
        QListWidget#navigation { background: transparent; border: none; outline: none; padding: 4px 10px; }
        QListWidget#navigation::item { color: #94A3B8; padding: 13px 12px; margin: 3px 0; border-radius: 10px; border-left: 3px solid transparent; }
        QListWidget#navigation::item:hover { background: rgba(255,255,255,12); color: #F1F5F9; }
        QListWidget#navigation::item:selected { background: rgba(34,211,238,28); color: #22D3EE; border-left: 3px solid #22D3EE; font-weight: 600; }
        QLabel#connectionLabel, QLabel#aiConnectionLabel { color: #94A3B8; font-size: 12px; padding: 4px 10px; }
        QLabel#connectionLabel[state="online"], QLabel#aiConnectionLabel[state="online"] { color: #34D399; }
        QLabel#connectionLabel[state="offline"], QLabel#aiConnectionLabel[state="offline"] { color: #F87171; }
        QLabel#pageTitle { font-size: 18px; font-weight: 700; color: #F1F5F9; }
        QLabel#pageSubtitle { color: #94A3B8; font-size: 12px; }
        QFrame#card, QFrame#statCard, QFrame#sidePanel { background: rgba(255,255,255,15); border: 1px solid rgba(255,255,255,31); border-radius: 16px; }
        QFrame#statCard:hover, QFrame#card:hover { border: 1px solid rgba(255,255,255,60); }
        QLabel#statTitle { color: #94A3B8; font-size: 12px; }
        QLabel#statValue { color: #F1F5F9; font-size: 30px; font-weight: 700; }
        QLabel#panelTitle { font-size: 18px; font-weight: 700; color: #F1F5F9; }
        QLabel#fieldValue { font-weight: 600; color: #E2E8F0; }
        QLabel#hintLabel { color: #94A3B8; font-size: 12px; }
        QPushButton { background: rgba(255,255,255,18); color: #E2E8F0; border: 1px solid rgba(255,255,255,25); border-radius: 10px; padding: 9px 16px; }
        QPushButton:hover { background: rgba(255,255,255,30); border: 1px solid rgba(34,211,238,110); }
        QPushButton:pressed { background: rgba(255,255,255,12); }
        QPushButton:disabled { background: rgba(255,255,255,8); color: #64748B; border: 1px solid rgba(255,255,255,12); }
        QPushButton[primary="true"] { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #22D3EE, stop:1 #6366F1); color: #0B1020; font-weight: 700; border: none; }
        QPushButton[primary="true"]:hover { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #4DE0F5, stop:1 #7B7EF5); }
        QPushButton[primary="true"]:pressed { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #1BB8D4, stop:1 #5457D6); }
        QPushButton[primary="true"]:disabled { background: rgba(255,255,255,10); color: #64748B; }
        QPushButton[danger="true"] { background: rgba(248,113,113,25); color: #F87171; border: 1px solid rgba(248,113,113,80); }
        QPushButton[danger="true"]:hover { background: rgba(248,113,113,45); }
        QPushButton[danger="true"]:disabled { background: rgba(255,255,255,8); color: #64748B; border: 1px solid rgba(255,255,255,12); }
        QLineEdit, QDateEdit, QComboBox, QDoubleSpinBox, QTextEdit {
            background: rgba(255,255,255,12); border: 1px solid rgba(255,255,255,31); border-radius: 10px;
            padding: 8px 10px; color: #F1F5F9; selection-background-color: #22D3EE; selection-color: #0B1020;
        }
        QLineEdit:focus, QDateEdit:focus, QComboBox:focus, QDoubleSpinBox:focus, QTextEdit:focus { border: 1px solid #22D3EE; }
        QLineEdit:disabled, QComboBox:disabled, QDoubleSpinBox:disabled { color: #64748B; background: rgba(255,255,255,6); }
        QComboBox::drop-down, QDateEdit::drop-down { border: none; width: 25px; }
        QComboBox::down-arrow { border-left: 4px solid transparent; border-right: 4px solid transparent; border-top: 5px solid #94A3B8; width: 0; height: 0; margin-right: 8px; }
        QDateEdit::down-arrow { border-left: 4px solid transparent; border-right: 4px solid transparent; border-top: 5px solid #94A3B8; width: 0; height: 0; margin-right: 8px; }
        QComboBox QAbstractItemView { background: #141A30; color: #F1F5F9; border: 1px solid rgba(255,255,255,31); selection-background-color: rgba(34,211,238,40); selection-color: #22D3EE; outline: none; }
        QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { background: rgba(255,255,255,15); border: none; width: 18px; }
        QDoubleSpinBox::up-button:hover, QDoubleSpinBox::down-button:hover { background: rgba(255,255,255,35); }
        QDoubleSpinBox::up-arrow { border-left: 4px solid transparent; border-right: 4px solid transparent; border-bottom: 5px solid #94A3B8; width: 0; height: 0; }
        QDoubleSpinBox::down-arrow { border-left: 4px solid transparent; border-right: 4px solid transparent; border-top: 5px solid #94A3B8; width: 0; height: 0; }
        QCalendarWidget QWidget#qt_calendar_navigationbar { background: #1B2340; }
        QCalendarWidget QToolButton { color: #F1F5F9; background: transparent; border: none; padding: 4px; }
        QCalendarWidget QToolButton::menu-indicator { image: none; }
        QCalendarWidget QAbstractItemView { background: #141A30; color: #E2E8F0; selection-background-color: #22D3EE; selection-color: #0B1020; }
        QTableWidget { background: #141A30; alternate-background-color: #182038; border: 1px solid rgba(255,255,255,31);
            border-radius: 12px; gridline-color: rgba(255,255,255,15); color: #E2E8F0;
            selection-background-color: rgba(34,211,238,45); selection-color: #F1F5F9; }
        QTableWidget::item { padding: 9px; border: none; }
        QHeaderView::section { background: #1B2340; color: #94A3B8; padding: 11px; border: none; font-weight: 600; }
        QTableCornerButton::section { background: #1B2340; border: none; }
        QScrollArea { border: none; background: transparent; }
        QScrollArea > QWidget > QWidget { background: transparent; }
        QGraphicsView#floorPlan { background: #111730; border: none; }
        QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
        QScrollBar::handle:vertical { background: rgba(255,255,255,40); border-radius: 4px; min-height: 30px; }
        QScrollBar::handle:vertical:hover { background: rgba(255,255,255,70); }
        QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }
        QScrollBar::handle:horizontal { background: rgba(255,255,255,40); border-radius: 4px; min-width: 30px; }
        QScrollBar::handle:horizontal:hover { background: rgba(255,255,255,70); }
        QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }
        QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
        QFrame#machineCard { background: rgba(255,255,255,15); border: 1px solid rgba(255,255,255,31); border-radius: 12px; }
        QFrame#machineCard[status="idle"] { border: 1px solid rgba(52,211,153,110); }
        QFrame#machineCard[status="active"] { border: 2px solid #38BDF8; }
        QFrame#machineCard[status="warning"] { border: 2px solid #FB923C; }
        QFrame#machineCard[selected="true"] { border: 2px solid #22D3EE; background: rgba(34,211,238,22); }
        QLabel#cardTitle { font-size: 18px; font-weight: 700; color: #F1F5F9; }
        QLabel#cardStatus { font-size: 12px; font-weight: 600; padding: 3px 7px; border-radius: 6px; }
        QLabel#cardStatus[status="idle"] { color: #34D399; background: rgba(52,211,153,25); }
        QLabel#cardStatus[status="active"] { color: #38BDF8; background: rgba(56,189,248,25); }
        QLabel#cardStatus[status="warning"] { color: #FB923C; background: rgba(251,146,60,30); }
        QLabel#cardSecondary { color: #94A3B8; font-size: 12px; }
        QLabel#cardFee { color: #F1F5F9; font-size: 20px; font-weight: 700; }
        QFrame#machineCard[compact="true"] QLabel#cardTitle { font-size: 15px; }
        QFrame#machineCard[compact="true"] QLabel#cardStatus { font-size: 10px; padding: 2px 4px; }
        QFrame#machineCard[compact="true"] QLabel#cardSecondary { font-size: 10px; }
        QFrame#machineCard[compact="true"] QLabel#cardFee { font-size: 16px; }
        QProgressBar#busyIndicator { border: none; background: rgba(255,255,255,15); border-radius: 2px; }
        QProgressBar#busyIndicator::chunk { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #22D3EE, stop:1 #6366F1); border-radius: 2px; }
        QLabel#noticeLabel { padding: 11px 16px; border-radius: 10px; margin: 14px 28px 0 28px; font-weight: 600; }
        QLabel#noticeLabel[kind="info"] { background: rgba(56,189,248,25); color: #38BDF8; border: 1px solid rgba(56,189,248,60); }
        QLabel#noticeLabel[kind="success"] { background: rgba(52,211,153,25); color: #34D399; border: 1px solid rgba(52,211,153,60); }
        QLabel#noticeLabel[kind="warning"] { background: rgba(251,146,60,25); color: #FB923C; border: 1px solid rgba(251,146,60,60); }
        QLabel#noticeLabel[kind="error"] { background: rgba(248,113,113,25); color: #F87171; border: 1px solid rgba(248,113,113,60); }
        QLabel#staleLabel { background: rgba(251,146,60,25); color: #FB923C; border: 1px solid rgba(251,146,60,60); padding: 9px 16px; margin: 14px 28px 0 28px; border-radius: 10px; }
        QLabel#emptyLabel { color: #94A3B8; padding: 18px; }
        QLabel#emptyTitle { color: #E2E8F0; font-size: 18px; font-weight: 600; }
        QFrame#separator { color: rgba(255,255,255,25); max-height: 1px; }
        QTextBrowser#chatBrowser { background: rgba(255,255,255,10); border: 1px solid rgba(255,255,255,31); border-radius: 16px; padding: 12px; }
        QFrame#aiSettingsPanel { background: transparent; border: none; }
        QToolButton#aiSettingsToggle { background: transparent; border: none; color: #CBD5E1; font-weight: 600; padding: 5px 6px; }
        QToolButton#aiSettingsToggle:hover { color: #22D3EE; }
        QLabel#brandIcon { background: rgba(244,247,251,235); border-radius: 10px; padding: 4px; }
        QLabel#areaImage, QLabel#dashboardArt { background: rgba(255,255,255,15); border-radius: 10px; }
        QDialog { background: #141A30; }
        QDialog QLabel { color: #F1F5F9; }
        QToolTip { background: #1B2340; color: #F1F5F9; border: 1px solid rgba(255,255,255,40); padding: 6px; }
    )qss"));
}

void MainWindow::buildUi() {
    auto *central = new GradientBackground(this);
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
    m_navigation->setIconSize(QSize(30, 30));
    const QList<QPair<QString, QString>> items = {
        {QStringLiteral("营业总览"), QStringLiteral(":/netbar/images/computer.png")},
        {QStringLiteral("机位管理"), QStringLiteral(":/netbar/images/hall.png")},
        {QStringLiteral("会员管理"), QStringLiteral(":/netbar/images/member_card.png")},
        {QStringLiteral("营业报表"), QStringLiteral(":/netbar/images/empty_report.png")},
        {QStringLiteral("AI 助手"), QStringLiteral(":/netbar/images/ai_avatar.png")}
    };
    for (const auto &item : items) {
        // AI 头像本身是彩色机器人，保留原色；其余线稿图标染成浅灰蓝以适配深色侧栏。
        const QIcon icon = item.first == QStringLiteral("AI 助手")
            ? QIcon(item.second)
            : QIcon(tintedPixmap(item.second, QColor(QStringLiteral("#9FB0CC")), QSize(64, 64)));
        auto *entry = new QListWidgetItem(icon, item.first, m_navigation);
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
    contentLayout->addWidget(m_noticeLabel);
    contentLayout->addWidget(m_staleLabel);
    m_pages = new QStackedWidget(content);
    m_pages->addWidget(createDashboardPage());
    m_pages->addWidget(createMachinesPage());
    m_pages->addWidget(createMembersPage());
    m_pages->addWidget(createReportsPage());
    m_pages->addWidget(createAiPage());
    contentLayout->addWidget(m_pages, 1);
    mainLayout->addWidget(content, 1);

    connect(m_navigation, &QListWidget::currentRowChanged, this, [this](int row) {
        m_pages->setCurrentIndex(row);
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
    setCentralWidget(central);
    setWindowTitle(QStringLiteral("NetBar · 网吧计时计费系统"));
}

QFrame *MainWindow::createStatCard(const QString &title, QLabel **value, const QString &accent) {
    auto *card = new StatCard(this);
    card->setObjectName(QStringLiteral("statCard"));
    card->setProperty("accent", accent);
    card->setMinimumHeight(112);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(20, 18, 20, 18);
    auto *titleLabel = new QLabel(title, card);
    titleLabel->setObjectName(QStringLiteral("statTitle"));
    *value = new QLabel(QStringLiteral("—"), card);
    (*value)->setObjectName(QStringLiteral("statValue"));
    layout->addWidget(titleLabel);
    layout->addStretch();
    layout->addWidget(*value);
    return card;
}

QWidget *MainWindow::createDashboardPage() {
    auto *page = new QWidget(this);
    auto *layout = pageLayout(page);
    auto *top = new QHBoxLayout;
    top->addWidget(pageHeader(QStringLiteral("营业总览"), QStringLiteral("实时掌握机位状态与今日经营情况"), page), 1);
    auto *dashboardArt = new QLabel(page);
    dashboardArt->setObjectName(QStringLiteral("dashboardArt"));
    dashboardArt->setFixedSize(190, 88);
    dashboardArt->setPixmap(croppedPixmap(QStringLiteral(":/netbar/images/standard_hall.jpg"), QSize(190, 88)));
    top->addWidget(dashboardArt, 0, Qt::AlignTop);
    auto *refresh = new QPushButton(QStringLiteral("刷新数据"), page);
    top->addWidget(refresh, 0, Qt::AlignTop);
    layout->addLayout(top);

    auto *stats = new QHBoxLayout;
    stats->setSpacing(16);
    stats->addWidget(createStatCard(QStringLiteral("今日收入"), &m_todayIncomeValue, QStringLiteral("blue")));
    stats->addWidget(createStatCard(QStringLiteral("今日上机时长"), &m_todayDurationValue, QStringLiteral("purple")));
    stats->addWidget(createStatCard(QStringLiteral("当前上机"), &m_onlineValue, QStringLiteral("green")));
    stats->addWidget(createStatCard(QStringLiteral("机位利用率"), &m_utilizationValue, QStringLiteral("orange")));
    stats->addWidget(createStatCard(QStringLiteral("余额预警"), &m_warningValue, QStringLiteral("red")));
    layout->addLayout(stats);

    auto *charts = new QHBoxLayout;
    charts->setSpacing(16);
    m_dashboardTrendChart = createChartView(page);
    m_dashboardMachineChart = createChartView(page);
    charts->addWidget(chartCard(m_dashboardTrendChart, page), 3);
    charts->addWidget(chartCard(m_dashboardMachineChart, page), 2);
    layout->addLayout(charts, 1);
    m_dashboardUpdated = new QLabel(QStringLiteral("等待数据更新"), page);
    m_dashboardUpdated->setObjectName(QStringLiteral("hintLabel"));
    layout->addWidget(m_dashboardUpdated, 0, Qt::AlignRight);
    connect(refresh, &QPushButton::clicked, this, [this] {
        refreshMachines();
        refreshMembers();
        refreshDashboard();
    });
    updateLineChart(m_dashboardTrendChart, {}, QStringLiteral("今日收入趋势"));
    updateMachineChart(m_dashboardMachineChart, {}, QStringLiteral("机位收入排行"));
    return page;
}

QWidget *MainWindow::createMachinesPage() {
    auto *page = new QWidget(this);
    auto *layout = pageLayout(page);
    auto *top = new QHBoxLayout;
    top->addWidget(pageHeader(QStringLiteral("网吧平面图"), QStringLiteral("大厅 8 台、包间 4 台 · 点击机位查看配置并完成上机、充值与结算"), page), 1);
    auto *zoomOut = new QPushButton(QStringLiteral("缩小"), page);
    auto *zoomIn = new QPushButton(QStringLiteral("放大"), page);
    auto *fit = new QPushButton(QStringLiteral("适应窗口"), page);
    auto *refresh = new QPushButton(QStringLiteral("刷新机位"), page);
    top->addWidget(zoomOut, 0, Qt::AlignTop);
    top->addWidget(zoomIn, 0, Qt::AlignTop);
    top->addWidget(fit, 0, Qt::AlignTop);
    top->addWidget(refresh, 0, Qt::AlignTop);
    layout->addLayout(top);

    auto *content = new QHBoxLayout;
    content->setSpacing(16);
    m_floorPlan = new FloorPlanWidget(page);
    m_floorPlan->setToolTip(QStringLiteral("绿色：空闲　蓝色：计费中　橙色：余额预警"));
    content->addWidget(m_floorPlan, 1);

    auto *panel = new QFrame(page);
    panel->setObjectName(QStringLiteral("sidePanel"));
    panel->setFixedWidth(340);
    auto *panelLayout = new QVBoxLayout(panel);
    panelLayout->setContentsMargins(20, 20, 20, 20);
    panelLayout->setSpacing(9);
    m_machineAreaImage = new QLabel(panel);
    m_machineAreaImage->setObjectName(QStringLiteral("areaImage"));
    m_machineAreaImage->setFixedSize(300, 96);
    m_machineAreaImage->setAlignment(Qt::AlignCenter);
    m_machineAreaImage->hide();
    panelLayout->addWidget(m_machineAreaImage);
    auto *titleRow = new QHBoxLayout;
    m_machineTitle = new QLabel(QStringLiteral("请选择机位"), panel);
    m_machineTitle->setObjectName(QStringLiteral("panelTitle"));
    m_machineStatus = new QLabel(QStringLiteral("—"), panel);
    m_machineStatus->setObjectName(QStringLiteral("cardStatus"));
    titleRow->addWidget(m_machineTitle);
    titleRow->addStretch();
    titleRow->addWidget(m_machineStatus);
    panelLayout->addLayout(titleRow);

    auto *details = new QFormLayout;
    details->setHorizontalSpacing(12);
    details->setVerticalSpacing(5);
    m_machineArea = new QLabel(QStringLiteral("—"), panel);
    m_machineConfig = new QLabel(QStringLiteral("—"), panel);
    m_machineRate = new QLabel(QStringLiteral("—"), panel);
    m_machineUser = new QLabel(QStringLiteral("—"), panel);
    m_machineStart = new QLabel(QStringLiteral("—"), panel);
    m_machineDuration = new QLabel(QStringLiteral("—"), panel);
    m_machineFee = new QLabel(QStringLiteral("—"), panel);
    for (auto *label : {m_machineArea, m_machineConfig, m_machineRate, m_machineUser, m_machineStart, m_machineDuration, m_machineFee})
        label->setObjectName(QStringLiteral("fieldValue"));
    m_machineConfig->setWordWrap(true);
    m_machineConfig->setTextFormat(Qt::RichText);
    details->addRow(QStringLiteral("所在区域"), m_machineArea);
    details->addRow(QStringLiteral("电脑配置"), m_machineConfig);
    details->addRow(QStringLiteral("计费单价"), m_machineRate);
    details->addRow(QStringLiteral("当前用户"), m_machineUser);
    details->addRow(QStringLiteral("开始时间"), m_machineStart);
    details->addRow(QStringLiteral("已用时长"), m_machineDuration);
    details->addRow(QStringLiteral("当前费用"), m_machineFee);
    panelLayout->addLayout(details);
    panelLayout->addWidget(separator(panel));

    m_memberSearch = new QLineEdit(panel);
    m_memberSearch->setPlaceholderText(QStringLiteral("搜索会员姓名或编号"));
    panelLayout->addWidget(m_memberSearch);
    m_userCombo = new QComboBox(panel);
    panelLayout->addWidget(m_userCombo);
    m_paymentCombo = new QComboBox(panel);
    m_paymentCombo->addItem(QStringLiteral("散客现金支付"), QStringLiteral("cash"));
    m_paymentCombo->addItem(QStringLiteral("散客扫码支付"), QStringLiteral("qrcode"));
    panelLayout->addWidget(m_paymentCombo);
    auto *actions = new QHBoxLayout;
    m_startButton = new QPushButton(QStringLiteral("上机登记"), panel);
    m_startButton->setProperty("primary", true);
    m_stopButton = new QPushButton(QStringLiteral("下机结算"), panel);
    m_stopButton->setProperty("danger", true);
    actions->addWidget(m_startButton);
    actions->addWidget(m_stopButton);
    panelLayout->addLayout(actions);
    m_machineHint = new QLabel(QStringLiteral("空闲机位上机即收取第一个计费单元的费用。"), panel);
    m_machineHint->setObjectName(QStringLiteral("hintLabel"));
    m_machineHint->setWordWrap(true);
    panelLayout->addWidget(m_machineHint);
    panelLayout->addWidget(separator(panel));

    auto *rechargeTitle = new QLabel(QStringLiteral("会员快捷充值"), panel);
    rechargeTitle->setObjectName(QStringLiteral("fieldValue"));
    panelLayout->addWidget(rechargeTitle);
    auto *rechargeRow = new QHBoxLayout;
    m_machineRechargeAmount = new QDoubleSpinBox(panel);
    m_machineRechargeAmount->setRange(0.01, 10000.0);
    m_machineRechargeAmount->setDecimals(2);
    m_machineRechargeAmount->setValue(100.0);
    m_machineRechargeAmount->setPrefix(QStringLiteral("¥ "));
    m_machineRechargeButton = new QPushButton(QStringLiteral("充值"), panel);
    rechargeRow->addWidget(m_machineRechargeAmount);
    rechargeRow->addWidget(m_machineRechargeButton);
    panelLayout->addLayout(rechargeRow);
    panelLayout->addStretch();
    content->addWidget(panel);
    layout->addLayout(content, 1);

    connect(zoomIn, &QPushButton::clicked, m_floorPlan, &FloorPlanWidget::zoomIn);
    connect(zoomOut, &QPushButton::clicked, m_floorPlan, &FloorPlanWidget::zoomOut);
    connect(fit, &QPushButton::clicked, m_floorPlan, &FloorPlanWidget::resetZoom);
    connect(refresh, &QPushButton::clicked, this, [this] { refreshMembers(); refreshMachines(); });
    connect(m_startButton, &QPushButton::clicked, this, &MainWindow::startSession);
    connect(m_stopButton, &QPushButton::clicked, this, &MainWindow::stopSession);
    connect(m_memberSearch, &QLineEdit::textChanged, this, &MainWindow::updateMemberCombo);
    connect(m_userCombo, &QComboBox::currentIndexChanged, this, &MainWindow::updateMachinePanel);
    connect(m_machineRechargeButton, &QPushButton::clicked, this, [this] {
        const QJsonObject machine = selectedMachine();
        const int activeMember = machine["member_id"].toInt();
        const int memberId = activeMember > 0 ? activeMember : m_userCombo->currentData().toInt();
        rechargeMember(memberId, qRound64(m_machineRechargeAmount->value() * 100));
    });
    updateMemberCombo();
    updateMachinePanel();
    return page;
}

QWidget *MainWindow::createMembersPage() {
    auto *page = new QWidget(this);
    auto *layout = pageLayout(page);
    layout->addWidget(pageHeader(QStringLiteral("会员管理"), QStringLiteral("开户、查询余额并为会员充值"), page));

    auto *controls = new QFrame(page);
    controls->setObjectName(QStringLiteral("card"));
    auto *controlLayout = new QHBoxLayout(controls);
    controlLayout->setContentsMargins(20, 14, 20, 14);
    m_memberTableSearch = new QLineEdit(controls);
    m_memberTableSearch->setPlaceholderText(QStringLiteral("搜索会员"));
    m_memberTableSearch->setClearButtonEnabled(true);
    m_newMemberName = new QLineEdit(controls);
    m_newMemberName->setPlaceholderText(QStringLiteral("输入新会员姓名"));
    m_newMemberName->setMaximumWidth(240);
    auto *addButton = new QPushButton(QStringLiteral("新增会员"), controls);
    addButton->setProperty("primary", true);
    auto *refresh = new QPushButton(QStringLiteral("刷新"), controls);
    controlLayout->addWidget(m_memberTableSearch, 1);
    controlLayout->addWidget(m_newMemberName);
    controlLayout->addWidget(addButton);
    controlLayout->addWidget(refresh);
    layout->addWidget(controls);

    m_memberTable = new QTableWidget(page);
    m_memberTable->setColumnCount(4);
    m_memberTable->setHorizontalHeaderLabels({QStringLiteral("会员号"), QStringLiteral("姓名"),
        QStringLiteral("余额（元）"), QStringLiteral("当前状态")});
    m_memberTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_memberTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_memberTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_memberTable->setAlternatingRowColors(true);
    m_memberTable->verticalHeader()->hide();
    m_memberTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_memberEmptyState = createEmptyState(QStringLiteral(":/netbar/images/empty_member.png"),
        QStringLiteral("还没有会员"), QStringLiteral("在上方输入姓名，即可创建第一位会员"), page);
    m_memberEmptyState->hide();
    layout->addWidget(m_memberEmptyState, 1);
    layout->addWidget(m_memberTable, 1);

    auto *recharge = new QFrame(page);
    recharge->setObjectName(QStringLiteral("card"));
    auto *rechargeLayout = new QHBoxLayout(recharge);
    rechargeLayout->setContentsMargins(20, 14, 20, 14);
    m_selectedMemberLabel = new QLabel(QStringLiteral("请先在表格中选择会员"), recharge);
    m_memberRechargeAmount = new QDoubleSpinBox(recharge);
    m_memberRechargeAmount->setRange(0.01, 10000.0);
    m_memberRechargeAmount->setDecimals(2);
    m_memberRechargeAmount->setValue(100.0);
    m_memberRechargeAmount->setPrefix(QStringLiteral("¥ "));
    m_rechargeButton = new QPushButton(QStringLiteral("确认充值"), recharge);
    m_rechargeButton->setProperty("primary", true);
    m_rechargeButton->setEnabled(false);
    rechargeLayout->addWidget(m_selectedMemberLabel, 1);
    rechargeLayout->addWidget(new QLabel(QStringLiteral("充值金额"), recharge));
    rechargeLayout->addWidget(m_memberRechargeAmount);
    rechargeLayout->addWidget(m_rechargeButton);
    layout->addWidget(recharge);

    connect(addButton, &QPushButton::clicked, this, &MainWindow::addMember);
    connect(m_newMemberName, &QLineEdit::returnPressed, this, &MainWindow::addMember);
    connect(refresh, &QPushButton::clicked, this, &MainWindow::refreshMembers);
    connect(m_rechargeButton, &QPushButton::clicked, this, &MainWindow::rechargeSelectedMember);
    connect(m_memberTable, &QTableWidget::itemSelectionChanged, this, [this] {
        const QJsonObject member = selectedMember();
        m_selectedMemberLabel->setText(member.isEmpty() ? QStringLiteral("请先在表格中选择会员")
            : QStringLiteral("已选择：%1（余额 %2 元）").arg(member["name"].toString(), money(member["balance"].toInteger())));
        m_rechargeButton->setEnabled(!member.isEmpty());
    });
    connect(m_memberTableSearch, &QLineEdit::textChanged, this, [this](const QString &text) {
        bool hasVisibleMember = false;
        for (int row = 0; row < m_memberTable->rowCount(); ++row) {
            const QString value = m_memberTable->item(row, 0)->text() + m_memberTable->item(row, 1)->text();
            const bool matches = value.contains(text, Qt::CaseInsensitive);
            m_memberTable->setRowHidden(row, !matches);
            hasVisibleMember = hasVisibleMember || matches;
        }
        m_memberTable->setVisible(hasVisibleMember);
        m_memberEmptyState->setVisible(!hasVisibleMember);
    });
    return page;
}

QWidget *MainWindow::createReportsPage() {
    auto *page = new QWidget(this);
    auto *layout = pageLayout(page);
    auto *top = new QHBoxLayout;
    top->addWidget(pageHeader(QStringLiteral("营业报表"), QStringLiteral("按日、月、机位分析收入、订单和上机时长"), page), 1);
    m_exportButton = new QPushButton(QStringLiteral("导出 CSV"), page);
    top->addWidget(m_exportButton, 0, Qt::AlignTop);
    layout->addLayout(top);

    auto *controls = new QFrame(page);
    controls->setObjectName(QStringLiteral("card"));
    auto *controlLayout = new QHBoxLayout(controls);
    controlLayout->setContentsMargins(20, 14, 20, 14);
    m_reportRangeCombo = new QComboBox(controls);
    m_reportRangeCombo->addItems({QStringLiteral("最近 7 天"), QStringLiteral("最近 30 天"),
                                  QStringLiteral("本月"), QStringLiteral("全部记录")});
    m_reportRangeCombo->setCurrentIndex(1);
    m_fromDate = new QDateEdit(QDate::currentDate().addDays(-29), controls);
    m_toDate = new QDateEdit(QDate::currentDate(), controls);
    for (auto *edit : {m_fromDate, m_toDate}) {
        edit->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
        edit->setCalendarPopup(true);
    }
    auto *query = new QPushButton(QStringLiteral("查询"), controls);
    query->setProperty("primary", true);
    controlLayout->addWidget(m_reportRangeCombo);
    controlLayout->addWidget(m_fromDate);
    controlLayout->addWidget(new QLabel(QStringLiteral("至"), controls));
    controlLayout->addWidget(m_toDate);
    controlLayout->addWidget(query);
    controlLayout->addStretch();
    layout->addWidget(controls);

    auto *charts = new QHBoxLayout;
    charts->setSpacing(16);
    m_reportTrendChart = createChartView(page);
    m_reportPaymentChart = createChartView(page);
    charts->addWidget(chartCard(m_reportTrendChart, page), 3);
    charts->addWidget(chartCard(m_reportPaymentChart, page), 2);
    layout->addLayout(charts, 1);

    m_reportEmpty = createEmptyState(QStringLiteral(":/netbar/images/empty_report.png"),
        QStringLiteral("当前范围暂无已结算账单"), QStringLiteral("可以调整日期范围，或先完成一笔下机结算"), page);
    m_reportEmpty->hide();
    layout->addWidget(m_reportEmpty);
    m_reportTable = new QTableWidget(page);
    m_reportTable->setColumnCount(5);
    m_reportTable->setHorizontalHeaderLabels({QStringLiteral("统计维度"), QStringLiteral("项目"),
        QStringLiteral("订单数"), QStringLiteral("收入（元）"), QStringLiteral("上机时长")});
    m_reportTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_reportTable->setAlternatingRowColors(true);
    m_reportTable->verticalHeader()->hide();
    m_reportTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    layout->addWidget(m_reportTable, 1);

    connect(query, &QPushButton::clicked, this, &MainWindow::refreshReport);
    connect(m_exportButton, &QPushButton::clicked, this, &MainWindow::exportReport);
    connect(m_reportRangeCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
        const QDate today = QDate::currentDate();
        m_toDate->setDate(today);
        if (index == 0) m_fromDate->setDate(today.addDays(-6));
        else if (index == 1) m_fromDate->setDate(today.addDays(-29));
        else if (index == 2) m_fromDate->setDate(QDate(today.year(), today.month(), 1));
        else m_fromDate->setDate(QDate(2000, 1, 1));
        refreshReport();
    });
    updateLineChart(m_reportTrendChart, {}, QStringLiteral("收入趋势"));
    updatePaymentChart(m_reportPaymentChart, {}, QStringLiteral("支付方式占比"));
    return page;
}

QWidget *MainWindow::createAiPage() {
    auto *page = new QWidget(this);
    auto *layout = pageLayout(page);
    auto *top = new QHBoxLayout;
    top->addWidget(pageHeader(QStringLiteral("AI 经营助手"), QStringLiteral("基于营业报表进行分析，不会直接访问数据库"), page), 1);
    auto *aiAvatar = new QLabel(page);
    aiAvatar->setPixmap(QPixmap(QStringLiteral(":/netbar/images/ai_avatar.png")).scaled(58, 58,
        Qt::KeepAspectRatio, Qt::SmoothTransformation));
    top->addWidget(aiAvatar, 0, Qt::AlignTop);
    m_aiStatusLabel = new QLabel(QStringLiteral("AI 连接状态未知"), page);
    m_aiStatusLabel->setObjectName(QStringLiteral("hintLabel"));
    top->addWidget(m_aiStatusLabel, 0, Qt::AlignTop);
    layout->addLayout(top);

    auto *settingsCard = new QFrame(page);
    settingsCard->setObjectName(QStringLiteral("card"));
    auto *settingsLayout = new QVBoxLayout(settingsCard);
    settingsLayout->setContentsMargins(14, 8, 14, 10);
    settingsLayout->setSpacing(0);
    auto *settingsHeader = new QHBoxLayout;
    m_aiSettingsButton = new QToolButton(settingsCard);
    m_aiSettingsButton->setObjectName(QStringLiteral("aiSettingsToggle"));
    m_aiSettingsButton->setText(QStringLiteral("DeepSeek 接口设置"));
    m_aiSettingsButton->setCheckable(true);
    m_aiSettingsButton->setChecked(false);
    m_aiSettingsButton->setArrowType(Qt::RightArrow);
    m_aiSettingsButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_aiSettingsButton->setCursor(Qt::PointingHandCursor);
    m_aiKeyStatus = new QLabel(settingsCard);
    m_aiKeyStatus->setObjectName(QStringLiteral("aiKeyStatus"));
    settingsHeader->addWidget(m_aiSettingsButton);
    settingsHeader->addStretch();
    settingsHeader->addWidget(m_aiKeyStatus);
    settingsLayout->addLayout(settingsHeader);

    m_aiSettingsPanel = new QFrame(settingsCard);
    m_aiSettingsPanel->setObjectName(QStringLiteral("aiSettingsPanel"));
    auto *settings = new QGridLayout(m_aiSettingsPanel);
    settings->setContentsMargins(6, 12, 6, 2);
    settings->setHorizontalSpacing(14);
    settings->setVerticalSpacing(9);
    auto keyLabel = new QLabel(QStringLiteral("DeepSeek API Key"), m_aiSettingsPanel);
    auto urlLabel = new QLabel(QStringLiteral("Base URL"), m_aiSettingsPanel);
    auto modelLabel = new QLabel(QStringLiteral("模型"), m_aiSettingsPanel);
    for (auto *label : {keyLabel, urlLabel, modelLabel}) label->setObjectName(QStringLiteral("statTitle"));
    settings->addWidget(keyLabel, 0, 0);
    settings->addWidget(urlLabel, 0, 1);
    settings->addWidget(modelLabel, 0, 2);
    m_aiApiKey = new QLineEdit(m_aiSettingsPanel);
    m_aiApiKey->setObjectName(QStringLiteral("aiApiKey"));
    m_aiApiKey->setEchoMode(QLineEdit::Password);
    m_aiApiKey->setMaxLength(512);
    m_aiApiKey->setPlaceholderText(QStringLiteral("输入 API Key，仅本次运行有效"));
    m_aiApiKey->setToolTip(QStringLiteral("密钥只保存在 UI 内存中，不写入文件、数据库或配置；关闭 UI 后自动清除。"));
    m_aiBaseUrl = new QLineEdit(QStringLiteral("https://api.deepseek.com"), m_aiSettingsPanel);
    m_aiBaseUrl->setObjectName(QStringLiteral("aiBaseUrl"));
    m_aiBaseUrl->setMaxLength(2048);
    m_aiModel = new QLineEdit(QStringLiteral("deepseek-flash"), m_aiSettingsPanel);
    m_aiModel->setObjectName(QStringLiteral("aiModel"));
    m_aiModel->setMaxLength(128);
    settings->addWidget(m_aiApiKey, 1, 0);
    settings->addWidget(m_aiBaseUrl, 1, 1);
    settings->addWidget(m_aiModel, 1, 2);
    settings->setColumnStretch(0, 3);
    settings->setColumnStretch(1, 3);
    settings->setColumnStretch(2, 2);
    auto *securityHint = new QLabel(QStringLiteral(
        "密钥仅随 AI 请求在本机三端间传递，AI 端用一次即丢弃，不会持久化。远程接口必须使用 HTTPS。"), m_aiSettingsPanel);
    securityHint->setObjectName(QStringLiteral("hintLabel"));
    securityHint->setWordWrap(true);
    settings->addWidget(securityHint, 2, 0, 1, 3);
    auto *clearKey = new QPushButton(QStringLiteral("清空密钥"), m_aiSettingsPanel);
    clearKey->setObjectName(QStringLiteral("clearAiKey"));
    settings->addWidget(clearKey, 3, 2, Qt::AlignRight);
    settingsLayout->addWidget(m_aiSettingsPanel);
    m_aiSettingsPanel->hide();
    auto updateKeyStatus = [this] {
        const bool filled = !m_aiApiKey->text().isEmpty();
        m_aiKeyStatus->setText(filled ? QStringLiteral("● 已填写 · 仅本次运行有效")
            : QStringLiteral("○ 未填写 · 将尝试使用环境变量"));
        m_aiKeyStatus->setStyleSheet(QStringLiteral("color:%1;font-size:12px;")
            .arg(filled ? QStringLiteral("#34D399") : QStringLiteral("#94A3B8")));
    };
    connect(m_aiSettingsButton, &QToolButton::toggled, this, [this](bool expanded) {
        m_aiSettingsPanel->setVisible(expanded);
        m_aiSettingsButton->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
    });
    connect(m_aiApiKey, &QLineEdit::textChanged, this, updateKeyStatus);
    connect(clearKey, &QPushButton::clicked, m_aiApiKey, &QLineEdit::clear);
    updateKeyStatus();
    layout->addWidget(settingsCard);

    auto *quickLayout = new QHBoxLayout;
    const QStringList prompts{QStringLiteral("分析近期营业情况"), QStringLiteral("比较各机位收入"), QStringLiteral("给出经营改进建议")};
    for (const QString &prompt : prompts) {
        auto *button = new QPushButton(prompt, page);
        quickLayout->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, prompt] {
            m_question->setPlainText(prompt);
            askAi();
        });
    }
    quickLayout->addStretch();
    layout->addLayout(quickLayout);

    m_chatBrowser = new QTextBrowser(page);
    m_chatBrowser->setObjectName(QStringLiteral("chatBrowser"));
    m_chatBrowser->setOpenExternalLinks(false);
    // AI 回复中的链接只展示，不自动访问 file:// 等本地或外部地址。
    m_chatBrowser->setOpenLinks(false);
    layout->addWidget(m_chatBrowser, 1);
    m_question = new QTextEdit(page);
    m_question->setPlaceholderText(QStringLiteral("输入经营问题，AI 将结合报表页所选日期范围的数据回答……"));
    m_question->setMaximumHeight(82);
    layout->addWidget(m_question);
    auto *actions = new QHBoxLayout;
    m_retryButton = new QPushButton(QStringLiteral("重试上一问题"), page);
    m_retryButton->setEnabled(false);
    m_aiButton = new QPushButton(QStringLiteral("发送"), page);
    m_aiButton->setProperty("primary", true);
    actions->addStretch();
    actions->addWidget(m_retryButton);
    actions->addWidget(m_aiButton);
    layout->addLayout(actions);
    connect(m_aiButton, &QPushButton::clicked, this, &MainWindow::askAi);
    connect(m_retryButton, &QPushButton::clicked, this, &MainWindow::retryAi);
    m_chatMessages.append(QJsonObject{{"role", "assistant"},
        {"content", QStringLiteral("你好，我可以结合营业报表分析收入、机位利用率和经营情况。请选择快捷问题或输入你的问题。")},
        {"state", "done"}});
    renderChat();
    return page;
}
