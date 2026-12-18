#include "clientwindow.h"

#include <QApplication>
#include <QStringList>

/*
 * 用法：
 *   chatclient.exe                                      —— 正常启动，手工填写参数
 *   chatclient.exe --connect 127.0.0.1:8888:Alice       —— 启动后自动连接（测试用）
 *   chatclient.exe --connect ... --demo demo/alice.txt  —— 登录后按脚本发送消息
 */
int main(int argc, char *argv[])
{
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ChatClient"));

    QString connectSpec;
    QString demoFile;
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromUtf8(argv[i]);
        if (arg == QLatin1String("--connect") && i + 1 < argc)
            connectSpec = QString::fromUtf8(argv[++i]);
        else if (arg == QLatin1String("--demo") && i + 1 < argc)
            demoFile = QString::fromUtf8(argv[++i]);
    }

    ClientWindow window;
    window.show();

    if (!demoFile.isEmpty())
        window.loadDemoScript(demoFile);

    if (!connectSpec.isEmpty()) {
        const QStringList parts = connectSpec.split(QLatin1Char(':'));
        if (parts.size() >= 3) {
            bool ok = false;
            const quint16 port = quint16(parts.at(1).toUShort(&ok));
            if (ok)
                window.startAutoConnect(parts.at(0), port, parts.at(2));
        }
    }

    return app.exec();
}