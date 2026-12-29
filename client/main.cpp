#include "mainwindow.h"
#include <QApplication>
#include <QIcon>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("NetBar 网吧计时计费系统"));
    app.setWindowIcon(QIcon(QStringLiteral(":/netbar/images/logo.png")));
    MainWindow window;
    window.setMinimumSize(1180, 720);
    window.resize(1440, 900);
    window.show();
    return app.exec();
}
