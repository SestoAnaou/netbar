#include "mainwindow.h"
#include <QApplication>
#include <QFont>
#include <QIcon>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("NetBar 网吧计时计费系统"));
#ifdef Q_OS_WIN
    QFont font(QStringLiteral("Microsoft YaHei"));
#else
    QFont font(QStringLiteral("PingFang SC"));
#endif
    font.setPixelSize(14);
    app.setFont(font);
    app.setWindowIcon(QIcon(QStringLiteral(":/netbar/images/logo.png")));
    MainWindow window;
    window.setMinimumSize(1180, 720);
    window.resize(1440, 900);
    window.show();
    return app.exec();
}
