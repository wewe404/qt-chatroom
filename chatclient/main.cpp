#include "clientwindow.h"
#include "protocol.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("chatclient"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Qt 多线程多用户聊天室客户端"));
    parser.addHelpOption();

    QCommandLineOption hostOption(
        QStringLiteral("host"),
        QStringLiteral("服务器 IP 或主机名，默认 127.0.0.1"),
        QStringLiteral("host"),
        QStringLiteral("127.0.0.1"));
    QCommandLineOption portOption(
        QStringLiteral("port"),
        QStringLiteral("服务器端口，默认 %1").arg(ChatProtocol::kDefaultPort),
        QStringLiteral("port"),
        QString::number(ChatProtocol::kDefaultPort));
    QCommandLineOption nickOption(
        QStringLiteral("nick"),
        QStringLiteral("登录昵称"),
        QStringLiteral("nick"));
    QCommandLineOption autoLoginOption(
        QStringLiteral("auto-login"),
        QStringLiteral("启动后用 --nick 自动登录（辅助调试与截图）"));
    QCommandLineOption sayOption(
        QStringLiteral("say"),
        QStringLiteral("登录 4 秒后自动发送一条消息（辅助调试与截图）"),
        QStringLiteral("text"));
    QCommandLineOption toOption(
        QStringLiteral("to"),
        QStringLiteral("配合 --say 使用：私聊对象，缺省表示广播给所有人"),
        QStringLiteral("nick"));
    parser.addOptions({hostOption, portOption, nickOption, autoLoginOption, sayOption, toOption});
    parser.process(app);

    bool ok = false;
    quint16 port = parser.value(portOption).toUShort(&ok);
    if (!ok || port == 0)
        port = ChatProtocol::kDefaultPort;

    ClientWindow window(parser.value(hostOption), port, parser.value(nickOption),
                        parser.isSet(autoLoginOption), parser.value(sayOption),
                        parser.value(toOption));
    window.show();
    return app.exec();
}
