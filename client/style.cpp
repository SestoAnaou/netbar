#include "mainwindow.h"
#include <QApplication>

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
        QListWidget#navigation::item:selected { background: rgba(150,118,255,28); color: #AB93FF; border-left: 3px solid #AB93FF; font-weight: 600; }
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
        QPushButton:hover { background: rgba(255,255,255,30); border: 1px solid rgba(150,118,255,110); }
        QPushButton:pressed { background: rgba(255,255,255,12); }
        QPushButton:disabled { background: rgba(255,255,255,8); color: #64748B; border: 1px solid rgba(255,255,255,12); }
        QPushButton[primary="true"] { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #AB93FF, stop:1 #6366F1); color: #0B1020; font-weight: 700; border: none; }
        QPushButton[primary="true"]:hover { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #4DE0F5, stop:1 #7B7EF5); }
        QPushButton[primary="true"]:pressed { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #1BB8D4, stop:1 #5457D6); }
        QPushButton[primary="true"]:disabled { background: rgba(255,255,255,10); color: #64748B; }
        QPushButton[danger="true"] { background: rgba(248,113,113,25); color: #F87171; border: 1px solid rgba(248,113,113,80); }
        QPushButton[danger="true"]:hover { background: rgba(248,113,113,45); }
        QPushButton[danger="true"]:disabled { background: rgba(255,255,255,8); color: #64748B; border: 1px solid rgba(255,255,255,12); }
        QSpinBox, QTimeEdit, QLineEdit, QDateEdit, QComboBox, QDoubleSpinBox, QTextEdit {
            background: rgba(255,255,255,12); border: 1px solid rgba(255,255,255,31); border-radius: 10px;
            padding: 8px 10px; color: #F1F5F9; selection-background-color: #AB93FF; selection-color: #0B1020;
        }
        QSpinBox:focus, QTimeEdit:focus, QLineEdit:focus, QDateEdit:focus, QComboBox:focus, QDoubleSpinBox:focus, QTextEdit:focus { border: 1px solid #AB93FF; }
        QLineEdit:disabled, QComboBox:disabled, QDoubleSpinBox:disabled { color: #64748B; background: rgba(255,255,255,6); }
        QComboBox::drop-down, QDateEdit::drop-down { border: none; width: 25px; }
        QComboBox::down-arrow { border-left: 4px solid transparent; border-right: 4px solid transparent; border-top: 5px solid #94A3B8; width: 0; height: 0; margin-right: 8px; }
        QDateEdit::down-arrow { border-left: 4px solid transparent; border-right: 4px solid transparent; border-top: 5px solid #94A3B8; width: 0; height: 0; margin-right: 8px; }
        QComboBox QAbstractItemView { background: #171A21; color: #F1F5F9; border: 1px solid rgba(255,255,255,31); selection-background-color: rgba(150,118,255,40); selection-color: #AB93FF; outline: none; }
        QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { background: rgba(255,255,255,15); border: none; width: 18px; }
        QDoubleSpinBox::up-button:hover, QDoubleSpinBox::down-button:hover { background: rgba(255,255,255,35); }
        QDoubleSpinBox::up-arrow { border-left: 4px solid transparent; border-right: 4px solid transparent; border-bottom: 5px solid #94A3B8; width: 0; height: 0; }
        QDoubleSpinBox::down-arrow { border-left: 4px solid transparent; border-right: 4px solid transparent; border-top: 5px solid #94A3B8; width: 0; height: 0; }
        QCalendarWidget QWidget#qt_calendar_navigationbar { background: #20232C; }
        QCalendarWidget QToolButton { color: #F1F5F9; background: transparent; border: none; padding: 4px; }
        QCalendarWidget QToolButton::menu-indicator { image: none; }
        QCalendarWidget QAbstractItemView { background: #171A21; color: #E2E8F0; selection-background-color: #AB93FF; selection-color: #0B1020; }
        QTableWidget { background: #171A21; alternate-background-color: #191D25; border: 1px solid rgba(255,255,255,31);
            border-radius: 12px; gridline-color: rgba(255,255,255,15); color: #E2E8F0;
            selection-background-color: rgba(150,118,255,45); selection-color: #F1F5F9; }
        QTableWidget::item { padding: 9px; border: none; }
        QHeaderView::section { background: #20232C; color: #94A3B8; padding: 11px; border: none; font-weight: 600; }
        QTableCornerButton::section { background: #20232C; border: none; }
        QScrollArea { border: none; background: transparent; }
        QScrollArea > QWidget > QWidget { background: transparent; }
        QGraphicsView#floorPlan { background: #101218; border: none; }
        QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
        QScrollBar::handle:vertical { background: rgba(255,255,255,40); border-radius: 4px; min-height: 30px; }
        QScrollBar::handle:vertical:hover { background: rgba(255,255,255,70); }
        QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }
        QScrollBar::handle:horizontal { background: rgba(255,255,255,40); border-radius: 4px; min-width: 30px; }
        QScrollBar::handle:horizontal:hover { background: rgba(255,255,255,70); }
        QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }
        QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
        QFrame#machineCard { background: rgba(255,255,255,15); border: 1px solid rgba(255,255,255,31); border-radius: 12px; }
        QFrame#machineCard[status="idle"] { border: 1px solid #424650; }
        QFrame#machineCard[status="active"] { border: 2px solid #34D399; }
        QFrame#machineCard[status="warning"] { border: 2px solid #FB923C; }
        QFrame#machineCard[selected="true"] { border: 2px solid #AB93FF; background: rgba(150,118,255,22); }
        QLabel#cardTitle { font-size: 18px; font-weight: 700; color: #F1F5F9; }
        QLabel#cardStatus { font-size: 12px; font-weight: 600; padding: 3px 7px; border-radius: 6px; }
        QLabel#cardStatus[status="idle"] { color: #A4AAB8; background: #282C36; }
        QLabel#cardStatus[status="active"] { color: #34D399; background: rgba(52,211,153,25); }
        QLabel#cardStatus[status="warning"] { color: #FB923C; background: rgba(251,146,60,30); }
        QLabel#cardSecondary { color: #94A3B8; font-size: 12px; }
        QLabel#cardFee { color: #F1F5F9; font-size: 20px; font-weight: 700; }
        QFrame#machineCard[compact="true"] QLabel#cardTitle { font-size: 15px; }
        QFrame#machineCard[compact="true"] QLabel#cardStatus { font-size: 10px; padding: 2px 4px; }
        QFrame#machineCard[compact="true"] QLabel#cardSecondary { font-size: 10px; }
        QFrame#machineCard[compact="true"] QLabel#cardFee { font-size: 16px; }
        QProgressBar#busyIndicator { border: none; background: rgba(255,255,255,15); border-radius: 2px; }
        QProgressBar#busyIndicator::chunk { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #AB93FF, stop:1 #6366F1); border-radius: 2px; }
        QLabel#noticeLabel { padding: 11px 16px; border-radius: 10px; margin: 14px 28px 0 28px; font-weight: 600; }
        QLabel#noticeLabel[kind="info"] { background: rgba(52,211,153,25); color: #34D399; border: 1px solid rgba(52,211,153,60); }
        QLabel#noticeLabel[kind="success"] { background: rgba(52,211,153,25); color: #34D399; border: 1px solid rgba(52,211,153,60); }
        QLabel#noticeLabel[kind="warning"] { background: rgba(251,146,60,25); color: #FB923C; border: 1px solid rgba(251,146,60,60); }
        QLabel#noticeLabel[kind="error"] { background: rgba(248,113,113,25); color: #F87171; border: 1px solid rgba(248,113,113,60); }
        QLabel#staleLabel { background: rgba(251,146,60,25); color: #FB923C; border: 1px solid rgba(251,146,60,60); padding: 9px 16px; margin: 14px 28px 0 28px; border-radius: 10px; }
        QLabel#emptyLabel { color: #94A3B8; padding: 4px; }
        QLabel#emptyTitle { color: #E2E8F0; font-size: 18px; font-weight: 600; }
        QFrame#separator { color: rgba(255,255,255,25); max-height: 1px; }
        QTextBrowser#chatBrowser { background: rgba(255,255,255,10); border: 1px solid rgba(255,255,255,31); border-radius: 16px; padding: 12px; }
        QFrame#aiSettingsPanel { background: transparent; border: none; }
        QToolButton#aiSettingsToggle { background: transparent; border: none; color: #CBD5E1; font-weight: 600; padding: 5px 6px; }
        QToolButton#aiSettingsToggle:hover { color: #AB93FF; }
        QLabel#brandIcon { background: rgba(244,247,251,235); border-radius: 10px; padding: 4px; }
        QLabel#areaImage, QLabel#dashboardArt { background: rgba(255,255,255,15); border-radius: 10px; }
        QDialog { background: #171A21; }
        QDialog QLabel { color: #F1F5F9; }
        QToolTip { background: #20232C; color: #F1F5F9; border: 1px solid rgba(255,255,255,40); padding: 6px; }
        QWidget#central { background: #0B0D12; }
        QFrame#sideBar { background: #101218; }
        QFrame#card, QFrame#statCard, QFrame#sidePanel { background: #15181F; border: 1px solid #2B303C; border-radius: 14px; }
        QFrame#statCard[accent="hero"] { background: qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 #191B26,stop:1 #28203E); }
        QLabel#pageTitle { font-size: 26px; }
        QLabel#statTitle { font-size: 14px; }
        QLabel#statValue { font-size: 27px; }
        QLabel#panelTitle { font-size: 17px; }
        QPushButton[primary="true"]:enabled { background: #7954E8; color: white; }
        QPushButton[primary="true"]:hover:enabled { background: #906DFF; }
        QPushButton:checked, QListWidget#navigation::item:selected { background: #30254B; color: #D5C5FF; }
        QListWidget#navigation { padding: 0; }
        QListWidget#navigation::item { padding: 8px; }
        QLabel#memberPass { background: qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 #6745B9,stop:0.6 #34285D,stop:1 #201B34); border-radius: 14px; padding: 12px; font-weight: 600; font-size: 14px; }
        QListWidget#alerts { background: transparent; border: none; outline: none; }
        QListWidget#alerts::item { padding: 12px; color: #FDC466; border-bottom: 1px solid #30323B; }
        QListWidget#alerts::item:hover { background: #30283A; }
        QTableWidget::item { padding: 4px; border-bottom: 1px solid #252932; }
        QTableWidget::item:hover { background: #272939; }
        QHeaderView::section { padding: 7px; }
        QFrame#machineCard[status="active"] { background: #142A25; border: 1px solid #419B78; }
        QLabel#cardStatus[status="active"] { color: #68E2B5; background: #214037; }
        QFrame#machineCard[selected="true"] { border: 2px solid #A889FF; background: #30254B; }
        QProgressBar#busyIndicator::chunk { background: #34D399; }
        QLabel#noticeLabel { background: #242833; margin: 0; }
    )qss"));
}

