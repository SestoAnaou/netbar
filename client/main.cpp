#include "mainwindow.h"
#include <QApplication>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("NetBar 网吧计时计费系统"));
    MainWindow window;
    window.resize(1100, 720);
    window.show();
    return app.exec();
}
