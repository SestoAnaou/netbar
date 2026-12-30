#include "components.h"
#include "theme.h"
#include "mainwindow.h"
namespace UiParts {
// 统一线宽，按高分屏分辨率绘制导航与机位图标。
QIcon lineIcon(int index, QColor ink) {
    QPixmap pix(48,48);
    pix.fill(Qt::transparent);
    QPainter pen(&pix);
    pen.scale(2,2);
    pen.setRenderHint(QPainter::Antialiasing);
    pen.setPen(QPen(ink,1.7,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    switch (index) {
    case 0:
        for (int i=0; i<4; ++i) pen.drawRoundedRect(QRectF(3+i%2*10,3+i/2*10,7,7),1,1);
        break;
    case 1:
        pen.drawRoundedRect(QRectF(2,4,20,13),2,2);
        pen.drawLine(12,17,12,21);
        pen.drawLine(8,21,16,21);
        break;
    case 2:
        pen.drawEllipse(QPoint(12,7),4,4);
        pen.drawArc(QRectF(4,14,16,13),0,180*16);
        break;
    case 3:
        pen.drawLine(5,20,5,13);
        pen.drawLine(12,20,12,4);
        pen.drawLine(19,20,19,9);
        break;
    case 5:
        for (int i=0; i<3; ++i) {
            const int y=5+i*7, x=i==1 ? 15 : 8;
            pen.drawLine(2,y,x-3,y);
            pen.drawLine(x+3,y,22,y);
            pen.drawEllipse(QPoint(x,y),2,2);
        }
        break;
    default:
        pen.drawPolygon(QPolygon{{10,4},{13,11},{20,14},{13,16},{10,22},{7,16},{2,14},{7,11}});
        pen.drawLine(19,2,19,8);
        pen.drawLine(16,5,22,5);
    }
    pen.end();
    QIcon icon(pix);
    icon.addPixmap(pix,QIcon::Selected);
    return icon;
}

class MetricCard : public QFrame {
public:
    using QFrame::QFrame;
    void paintEvent(QPaintEvent *e) override {
        QFrame::paintEvent(e);
        if (width()<215) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto accent = property("accent").toString();
        const int busy = property("busy").toInt();
        if (accent=="purple") {
            QRectF ring(width()-86, height()/2-31,62,62);
            p.setPen(QPen(QColor("#313540"),7));
            p.drawEllipse(ring);
            p.setPen(QPen(QColor("#B395FF"),7,Qt::SolidLine,Qt::RoundCap));
            p.drawArc(ring,90*16,-busy*30*16);
        } else if (accent=="green") {
            p.setPen(Qt::NoPen);
            for (int i=0;i<12;++i) {
                p.setBrush(QColor(i<busy ? "#62DCAD" : "#353A46"));
                p.drawRoundedRect(width()-118+8*i,height()-35,5,17,2,2);
            }
        } else if (accent=="hero" && width()>335) {
            auto points=property("curve").toList();
            if (points.size()<2) return;
            double maxValue=1;
            for (const auto &v:points) maxValue=qMax(maxValue,v.toDouble());
            QPainterPath line;
            for (int i=0;i<points.size();++i) {
                QPointF pt(width()-152+132.0*i/(points.size()-1), height()-29-45*points[i].toDouble()/maxValue);
                if (i) line.lineTo(pt); else line.moveTo(pt);
            }
            p.setPen(QPen(QColor("#BA9CFF"),2));
            p.drawPath(line);
        }
    }
};

QVBoxLayout *section(const QString &title, QWidget *parent) {
    auto *box = new QFrame(parent);
    box->setObjectName("card");
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(18, 14, 18, 14);
    auto *header = new QLabel(title);
    header->setObjectName("panelTitle");
    layout->addWidget(header);
    return layout;
}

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
    view->setMinimumHeight(148);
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

QWidget *createEmptyState(const QString &image, const QString &title, const QString &subtitle, QWidget *parent) {
    auto *widget = new QWidget(parent);
    auto *layout = new QVBoxLayout(widget);
    layout->setContentsMargins(12, 8, 12, 8);
    layout->setSpacing(8);
    layout->setAlignment(Qt::AlignCenter);
    auto *icon = new QLabel(widget);
    icon->setPixmap(tintedPixmap(image, QColor(QStringLiteral("#8FA3C8")), QSize(62, 62)));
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

using namespace UiParts;
QFrame *MainWindow::createStatCard(const QString &title, QLabel **value, const QString &accent) {
    auto *card = new MetricCard(this);
    card->setObjectName(QStringLiteral("statCard"));
    card->setProperty("accent", accent);
    card->setMinimumHeight(88);
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(18, 12, 18, 12);
    auto *titleLabel = new QLabel(title, card);
    titleLabel->setObjectName(QStringLiteral("statTitle"));
    *value = new QLabel(QStringLiteral("—"), card);
    (*value)->setObjectName(QStringLiteral("statValue"));
    layout->addWidget(titleLabel);
    layout->addStretch();
    layout->addWidget(*value);
    return card;
}

