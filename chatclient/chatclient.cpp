#include "chatclient.h"

#include "protocol.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QTcpSocket>
#include <QTimer>

ChatClient::ChatClient(QObject *parent)
    : QObject(parent)
{
    m_socket = new QTcpSocket(this);
    m_connectTimer = new QTimer(this);
    m_connectTimer->setSingleShot(true);

    connect(m_socket, &QTcpSocket::connected, this, &ChatClient::onConnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &ChatClient::onReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, &ChatClient::onDisconnected);
    connect(m_socket, &QAbstractSocket::errorOccurred, this, &ChatClient::onErrorOccurred);
    connect(m_connectTimer, &QTimer::timeout, this, &ChatClient::onConnectTimeout);
}

ChatClient::~ChatClient()
{
    m_socket->abort();
}

bool ChatClient::isLoggedIn() const
{
    return m_state == State::LoggedIn;
}

void ChatClient::login(const QString &host, quint16 port, const QString &nick)
{
    // 允许重新登录：先清理旧连接
    m_state = State::Idle;
    m_socket->abort();
    m_connectTimer->stop();
    m_buffer.clear();

    m_nick = nick;
    m_state = State::Connecting;
    m_connectTimer->start(5000);
    m_socket->connectToHost(host, port);
}

void ChatClient::leave()
{
    if (m_state == State::LoggedIn) {
        m_state = State::Leaving;
        QJsonObject object;
        object.insert(QStringLiteral("type"), QLatin1String(ChatProtocol::kLogout));
        sendJson(object);
        // 等待服务器处理 logout 并关闭连接；2 秒兜底，避免服务器无响应时界面停在“退出中”
        QTimer::singleShot(2000, this, [this]() {
            if (m_state == State::Leaving)
                m_socket->abort();
        });
    } else if (m_state == State::Connecting || m_state == State::AwaitingLogin) {
        m_state = State::Leaving;
        m_connectTimer->stop();
        m_socket->abort();
        emit left();
    } else {
        emit left();
    }
}

void ChatClient::sendMessage(const QString &text)
{
    if (m_state != State::LoggedIn)
        return;
    QJsonObject object;
    object.insert(QStringLiteral("type"), QLatin1String(ChatProtocol::kMessage));
    object.insert(QStringLiteral("text"), text);
    sendJson(object);
}

void ChatClient::sendPrivate(const QString &receiver, const QString &text)
{
    if (m_state != State::LoggedIn)
        return;
    QJsonObject object;
    object.insert(QStringLiteral("type"), QLatin1String(ChatProtocol::kPrivate));
    object.insert(QStringLiteral("receiver"), receiver);
    object.insert(QStringLiteral("text"), text);
    sendJson(object);
}

void ChatClient::sendJson(const QJsonObject &object)
{
    if (m_socket->state() != QAbstractSocket::ConnectedState)
        return;
    m_socket->write(ChatProtocol::toJsonLine(object));
}

void ChatClient::onConnected()
{
    if (m_state != State::Connecting)
        return;

    m_connectTimer->stop();
    m_state = State::AwaitingLogin;

    QJsonObject object;
    object.insert(QStringLiteral("type"), QLatin1String(ChatProtocol::kLogin));
    object.insert(QStringLiteral("username"), m_nick);
    sendJson(object);
}

void ChatClient::onReadyRead()
{
    if (m_state != State::AwaitingLogin && m_state != State::LoggedIn) {
        m_socket->readAll();
        return;
    }

    m_buffer += m_socket->readAll();
    while (true) {
        const int newline = m_buffer.indexOf('\n');
        if (newline < 0)
            break;
        QByteArray line = m_buffer.left(newline);
        m_buffer.remove(0, newline + 1);
        line = line.trimmed();
        if (!line.isEmpty())
            handleLine(line);
    }

    if (m_buffer.size() > ChatProtocol::kMaxLineBytes) {
        m_buffer.clear();
        emit serverError(QStringLiteral("服务器返回的消息超过长度限制"));
    }
}

void ChatClient::handleLine(const QByteArray &line)
{
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(line, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        emit serverError(QStringLiteral("服务器返回了无法解析的数据"));
        return;
    }
    const QJsonObject object = doc.object();
    const QString type = object.value(QStringLiteral("type")).toString();

    if (type == QLatin1String(ChatProtocol::kUserList)) {
        const QStringList users = ChatProtocol::stringListFromObject(object, "userlist");
        if (m_state == State::AwaitingLogin) {
            m_state = State::LoggedIn;
            emit loginSucceeded(users);
        } else if (m_state == State::LoggedIn) {
            emit userListChanged(users);
        }
    } else if (type == QLatin1String(ChatProtocol::kError)) {
        const QString message = object.value(QStringLiteral("message")).toString();
        if (m_state == State::AwaitingLogin) {
            // 登录被拒绝：回到空闲状态并断开，界面显示服务器返回的原因
            const QString reason = message.isEmpty() ? QStringLiteral("登录失败") : message;
            m_state = State::Idle;
            m_connectTimer->stop();
            m_socket->disconnectFromHost();
            emit loginFailed(reason);
        } else if (m_state == State::LoggedIn) {
            emit serverError(message.isEmpty() ? QStringLiteral("服务器返回错误") : message);
        }
    } else if (type == QLatin1String(ChatProtocol::kMessage)) {
        if (m_state == State::LoggedIn)
            emit messageReceived(object.value(QStringLiteral("sender")).toString(),
                                 object.value(QStringLiteral("text")).toString());
    } else if (type == QLatin1String(ChatProtocol::kPrivate)) {
        if (m_state == State::LoggedIn)
            emit privateMessageReceived(object.value(QStringLiteral("sender")).toString(),
                                        object.value(QStringLiteral("receiver")).toString(),
                                        object.value(QStringLiteral("text")).toString());
    }
    // newuser 只影响其他客户端；本客户端以 userlist 为准更新用户列表
}

void ChatClient::onDisconnected()
{
    m_connectTimer->stop();
    const State state = m_state;
    m_state = State::Idle;

    if (state == State::Leaving) {
        emit left();
    } else if (state == State::LoggedIn) {
        emit connectionLost(QStringLiteral("与服务器的连接已断开"));
    } else if (state == State::Connecting || state == State::AwaitingLogin) {
        emit connectionFailed(QStringLiteral("连接服务器失败：连接已关闭"));
    }
}

void ChatClient::onErrorOccurred(QAbstractSocket::SocketError error)
{
    Q_UNUSED(error);
    if (m_state == State::Connecting) {
        const QString reason = m_socket->errorString();
        m_connectTimer->stop();
        m_state = State::Idle;
        emit connectionFailed(reason);
    }
    // 其他状态由 disconnected 统一通知界面
}

void ChatClient::onConnectTimeout()
{
    if (m_state != State::Connecting)
        return;
    m_state = State::Idle;
    m_connectTimer->stop();
    m_socket->abort();
    emit connectionFailed(QStringLiteral("连接服务器超时（5 秒）"));
}
