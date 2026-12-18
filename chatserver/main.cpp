#include "protocol.h"
#include "serverwindow.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QTimer>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("chatserver"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Qt 多线程多用户聊天室服务器"));
    parser.addHelpOption();

    QCommandLineOption portOption(
        QStringLiteral("port"),
        QStringLiteral("监听端口，默认 %1").arg(ChatProtocol::kDefaultPort),
        QStringLiteral("port"),
        QString::number(ChatProtocol::kDefaultPort));
    QCommandLineOption logOption(
        QStringLiteral("log-file"),
        QStringLiteral("服务器日志文件路径，默认当前目录 server.log"),
        QStringLiteral("path"));
    QCommandLineOption autoStartOption(
        QStringLiteral("autostart"),
        QStringLiteral("启动后自动开始监听（便于测试与截图）"));
    parser.addOptions({portOption, logOption, autoStartOption});
    parser.process(app);

    bool ok = false;
    quint16 port = parser.value(portOption).toUShort(&ok);
    if (!ok || port == 0)
        port = ChatProtocol::kDefaultPort;

    ServerWindow window;
    window.setPort(port);
    const QString logPath = parser.value(logOption);
    if (!logPath.isEmpty())
        window.setLogFilePath(logPath);
    window.show();

    if (parser.isSet(autoStartOption)) {
        QTimer::singleShot(300, &window, &ServerWindow::autoStart);
    }

    return app.exec();
}
