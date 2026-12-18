#ifndef CHATCLIENT_H
#define CHATCLIENT_H

#include <QAbstractSocket>
#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>

class QTcpSocket;
class QTimer;

// 客户端的网络与协议处理类（位于 GUI 线程）：
// QTcpSocket 使用事件驱动（readyRead/connected/disconnected），不会阻塞界面。
class ChatClient : public QObject
{
    Q_OBJECT
public:
    explicit ChatClient(QObject *parent = nullptr);
    ~ChatClient() override;

    void login(const QString &host, quint16 port, const QString &nick);
    void leave();
    void sendMessage(const QString &text);
    void sendPrivate(const QString &receiver, const QString &text);
    bool isLoggedIn() const;

signals:
    void loginSucceeded(const QStringList &users);
    void loginFailed(const QString &reason);
    void connectionFailed(const QString &reason);
    void connectionLost(const QString &reason);
    void left();
    void userListChanged(const QStringList &users);
    void messageReceived(const QString &sender, const QString &text);
    void privateMessageReceived(const QString &sender, const QString &receiver, const QString &text);
    void serverError(const QString &message);

private slots:
    void onConnected();
    void onReadyRead();
    void onDisconnected();
    void onErrorOccurred(QAbstractSocket::SocketError error);
    void onConnectTimeout();

private:
    enum class State { Idle, Connecting, AwaitingLogin, LoggedIn, Leaving };

    void sendJson(const QJsonObject &object);
    void handleLine(const QByteArray &line);

    QTcpSocket *m_socket = nullptr;
    QTimer *m_connectTimer = nullptr;
    QByteArray m_buffer;
    QString m_nick;
    State m_state = State::Idle;
};

#endif // CHATCLIENT_H
