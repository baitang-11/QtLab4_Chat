#include "chatserver.h"
#include "serverwindow.h"

#include <QApplication>
#include <QCoreApplication>
#include <QTimer>

#include <cstdio>

/*
 * 两种运行方式：
 *   chatserver.exe                                   —— 带界面的服务器（实验演示，默认）
 *   chatserver.exe --headless [--port=8888]          —— 无界面服务器，日志输出到标准输出，
 *                                                      供并发/异常自动化测试脚本使用
 *   chatserver.exe --autostart [--port=8888]         —— 带界面启动后自动监听，便于批量演示/截图
 */
int main(int argc, char *argv[])
{
    bool headless = false;
    bool autoStart = false;
    bool hasSeconds = false;
    int seconds = 0;
    quint16 port = 8888;

    for (int i = 1; i < argc; ++i) {
        const QByteArray arg(argv[i]);
        if (arg == "--headless") {
            headless = true;
        } else if (arg == "--autostart") {
            autoStart = true;
        } else if (arg.startsWith("--port=")) {
            port = quint16(arg.mid(7).toUShort());
        } else if (arg.startsWith("--seconds=")) {
            seconds = arg.mid(10).toInt();
            hasSeconds = true;
        }
    }

    if (headless) {
        QCoreApplication app(argc, argv);

        ChatServer server;
        QObject::connect(&server, &ChatServer::logLine, [](const QString &line) {
            const QByteArray utf8 = line.toUtf8() + '\n';
            fwrite(utf8.constData(), 1, size_t(utf8.size()), stdout);
            fflush(stdout);
        });

        QString error;
        if (!server.startServer(port, &error)) {
            fprintf(stderr, "start failed: %s\n", error.toUtf8().constData());
            return 1;
        }
        fprintf(stdout, "SERVER_READY %u\n", unsigned(port));
        fflush(stdout);

        if (hasSeconds && seconds > 0) {
            QTimer::singleShot(seconds * 1000, &app, [&server]() {
                server.stopServer(3000);
                qApp->quit();
            });
        }
        return app.exec();
    }

    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication guiApp(argc, argv);
    guiApp.setApplicationName(QStringLiteral("ChatServer"));

    ServerWindow window;
    window.show();

    if (autoStart)
        QTimer::singleShot(300, &window, [&window, port]() { window.autoStart(port); });

    return guiApp.exec();
}