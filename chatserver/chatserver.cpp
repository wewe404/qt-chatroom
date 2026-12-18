#include "chatserver.h"

#include "clientsession.h"
#include "messagetask.h"
#include "protocol.h"

#include <QDateTime>
#include <QDir>
#include <QHostAddress>
#include <QJsonArray>
#include <QThread>
#include <QTcpSocket>

// ---------------------------------------------------------------- ChatTcpServer

ChatTcpServer::ChatTcpServer(QObject *parent)
    : QTcpServer(parent)
{
}

void ChatTcpServer::incomingConnection(qintptr socketDescriptor)
{
    // 默认实现会创建 QTcpSocket；这里不自建，而是把描述符交给会话线程。
    emit descriptorReceived(socketDescriptor);
}

// ---------------------------------------------------------------- ChatServer

ChatServer::ChatServer(QObject *parent)
    : QObject(parent)
    , m_pool(this)
    , m_inFlight(ChatProtocol::kMaxInFlightMessages)
{
    // 线程池只负责解析 JSON，最大并发线程数限制在 2~8 之间
    m_pool.setMaxThreadCount(qBound(2, QThread::idealThreadCount(), 8));
    m_pool.setExpiryTimeout(30000);
}

ChatServer::~ChatServer()
{
    if (m_running)
        stopServer();
    if (m_tcpServer)
        m_tcpServer->close();
}

void ChatServer::setLogFilePath(const QString &path)
{
    m_logFilePath = path;
}

QString ChatServer::logFilePath() const
{
    return m_logFilePath;
}

bool ChatServer::isRunning() const
{
    return m_running;
}

quint16 ChatServer::port() const
{
    return m_port;
}

QString ChatServer::lastError() const
{
    return m_lastError;
}

void ChatServer::log(const QString &text)
{
    const QString line = QStringLiteral("[%1] %2")
                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")),
                                  text);
    if (m_logFile.isOpen()) {
        m_logFile.write(line.toUtf8());
        m_logFile.write("\n");
        m_logFile.flush();
    }
    emit logMessage(line);
}

bool ChatServer::startServer(quint16 port)
{
    if (m_running)
        return true;
    m_lastError.clear();

    if (port == 0)
        port = ChatProtocol::kDefaultPort;
    if (m_logFilePath.isEmpty())
        m_logFilePath = QDir::current().filePath(QStringLiteral("server.log"));

    if (m_logFile.isOpen())
        m_logFile.close();
    m_logFile.setFileName(m_logFilePath);
    if (!m_logFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        log(QStringLiteral("无法打开日志文件 %1：%2")
                .arg(QDir::toNativeSeparators(m_logFilePath), m_logFile.errorString()));
    } else {
        log(QStringLiteral("日志文件：%1").arg(QDir::toNativeSeparators(m_logFilePath)));
    }

    if (!m_tcpServer) {
        m_tcpServer = new ChatTcpServer(this);
        connect(m_tcpServer, &ChatTcpServer::descriptorReceived,
                this, &ChatServer::onDescriptorReceived);
    }

    if (!m_tcpServer->listen(QHostAddress::AnyIPv4, port)) {
        m_lastError = m_tcpServer->errorString();
        log(QStringLiteral("服务器启动失败，监听端口 %1 失败：%2").arg(port).arg(m_lastError));
        if (m_logFile.isOpen())
            m_logFile.close();
        return false;
    }

    m_port = port;
    m_running = true;
    log(QStringLiteral("服务器已启动，正在监听端口 %1").arg(port));
    log(QStringLiteral("等待客户端连接..."));
    emit runningChanged(true);
    return true;
}

void ChatServer::stopServer()
{
    if (!m_running)
        return;

    m_running = false;
    log(QStringLiteral("正在停止服务器..."));

    if (m_tcpServer)
        m_tcpServer->close();

    const QList<ClientSession *> sessions = m_sessions.values();
    for (ClientSession *session : sessions)
        session->requestStop(QStringLiteral("服务器停止"));
    for (ClientSession *session : sessions)
        session->wait(3000);

    m_sessions.clear();
    m_userSessions.clear();
    m_sessionUsers.clear();

    for (ClientSession *session : sessions)
        session->deleteLater();

    // 等线程池里所有 JSON 解析任务结束，再允许销毁信号量
    m_pool.waitForDone(5000);

    log(QStringLiteral("服务器已停止"));
    if (m_logFile.isOpen())
        m_logFile.close();
    emit runningChanged(false);
}

void ChatServer::onDescriptorReceived(qintptr descriptor)
{
    if (!m_running) {
        // 停止过程中的迟到连接：直接关闭描述符
        QTcpSocket guard;
        guard.setSocketDescriptor(descriptor);
        guard.abort();
        return;
    }

    const quint64 id = ++m_nextSessionId;
    ClientSession *session = new ClientSession(descriptor, id, &m_inFlight, this);
    m_sessions.insert(id, session);
    connect(session, &ClientSession::lineReceived, this, &ChatServer::onLineReceived);
    connect(session, &ClientSession::sessionError, this, &ChatServer::onSessionError);
    connect(session, &ClientSession::sessionEnded, this, &ChatServer::onSessionEnded);

    log(QStringLiteral("新的用户连接上了（会话 #%1）").arg(id));
    session->start();
}

void ChatServer::onLineReceived(quint64 sessionId, const QString &line)
{
    if (!m_running || !m_sessions.contains(sessionId)) {
        // 会话已结束/服务器已停止：归还会话线程取得的许可
        m_inFlight.release();
        return;
    }

    const QString username = m_sessionUsers.value(sessionId);
    const QString label = username.isEmpty()
                              ? QStringLiteral("会话 #%1").arg(sessionId)
                              : username;
    log(QStringLiteral("[%1] JSON received %2").arg(label, line));

    // 解析工作交给线程池，主线程继续处理网络事件和界面事件
    m_pool.start(new MessageTask(sessionId, line, &m_inFlight, this));
}

void ChatServer::onSessionError(quint64 sessionId, const QString &message)
{
    if (!m_sessions.contains(sessionId))
        return;
    log(QStringLiteral("[会话 #%1] 协议错误：%2").arg(sessionId).arg(message));
    sendError(sessionId, message);
    if (ClientSession *session = m_sessions.value(sessionId, nullptr))
        session->requestStop(QStringLiteral("协议错误"));
}

void ChatServer::onSessionEnded(quint64 sessionId, const QString &reason)
{
    if (!m_sessions.contains(sessionId))
        return;
    cleanupSession(sessionId, reason);
}

void ChatServer::handleParsed(quint64 sessionId, const QJsonObject &object,
                              const QString &parseError, const QString &rawLine)
{
    Q_UNUSED(rawLine);
    if (!m_running || !m_sessions.contains(sessionId))
        return;

    if (!parseError.isEmpty()) {
        log(QStringLiteral("[会话 #%1] JSON 解析失败：%2").arg(sessionId).arg(parseError));
        handleJsonError(sessionId, parseError);
        return;
    }

    const QString type = object.value(QStringLiteral("type")).toString();
    if (type == QLatin1String(ChatProtocol::kLogin)) {
        handleLogin(sessionId, object);
    } else if (type == QLatin1String(ChatProtocol::kLogout)) {
        handleLogout(sessionId);
    } else if (type == QLatin1String(ChatProtocol::kMessage)) {
        handleMessage(sessionId, object);
    } else if (type == QLatin1String(ChatProtocol::kPrivate)) {
        handlePrivate(sessionId, object);
    } else {
        log(QStringLiteral("[会话 #%1] 未知消息类型：%2")
                .arg(sessionId)
                .arg(type.isEmpty() ? QStringLiteral("(空)") : type));
        sendError(sessionId, QStringLiteral("未知消息类型：%1").arg(type));
    }
}

void ChatServer::handleJsonError(quint64 sessionId, const QString &error)
{
    sendError(sessionId, QStringLiteral("JSON 解析失败：%1").arg(error));
}

void ChatServer::handleLogin(quint64 sessionId, const QJsonObject &object)
{
    if (m_sessionUsers.contains(sessionId)) {
        sendError(sessionId, QStringLiteral("该连接已经登录，不能重复登录"));
        return;
    }

    const QString name = object.value(QStringLiteral("username")).toString().trimmed();
    if (!ChatProtocol::isValidNickname(name)) {
        log(QStringLiteral("[会话 #%1] 登录失败：昵称不合法").arg(sessionId));
        sendError(sessionId, QStringLiteral("昵称不合法：不能为空、不能含空白字符，长度不超过 20 个字符"));
        return;
    }
    if (m_userSessions.contains(name)) {
        log(QStringLiteral("[会话 #%1] 登录失败：昵称 %2 已被占用").arg(sessionId).arg(name));
        sendError(sessionId, QStringLiteral("昵称“%1”已被占用，请更换昵称").arg(name));
        return;
    }

    m_sessionUsers.insert(sessionId, name);
    m_userSessions.insert(name, sessionId);
    log(QStringLiteral("用户 %1 登录成功（会话 #%2）").arg(name).arg(sessionId));

    // 先通知其他在线用户有新用户，再向所有人广播完整用户列表
    broadcastNewUser(name, sessionId);
    broadcastUserList();
}

void ChatServer::handleLogout(quint64 sessionId)
{
    ClientSession *session = m_sessions.value(sessionId, nullptr);
    if (!session)
        return;
    const QString name = m_sessionUsers.value(sessionId);
    if (name.isEmpty()) {
        log(QStringLiteral("[会话 #%1] 未登录连接请求退出").arg(sessionId));
        session->requestStop(QStringLiteral("客户端退出"));
        return;
    }
    log(QStringLiteral("用户 %1 主动退出（会话 #%2）").arg(name).arg(sessionId));
    session->requestStop(QStringLiteral("主动退出"));
}

void ChatServer::handleMessage(quint64 sessionId, const QJsonObject &object)
{
    const QString sender = m_sessionUsers.value(sessionId);
    if (sender.isEmpty()) {
        sendError(sessionId, QStringLiteral("请先登录再发送消息"));
        return;
    }

    QString text = object.value(QStringLiteral("text")).toString().trimmed();
    if (text.isEmpty()) {
        sendError(sessionId, QStringLiteral("消息内容不能为空"));
        return;
    }
    if (text.size() > ChatProtocol::kMaxMessageChars) {
        sendError(sessionId, QStringLiteral("消息内容不能超过 %1 个字符").arg(ChatProtocol::kMaxMessageChars));
        return;
    }
    if (text.contains(QLatin1Char('\n')) || text.contains(QLatin1Char('\r'))) {
        sendError(sessionId, QStringLiteral("消息内容不能包含换行"));
        return;
    }

    QJsonObject out;
    out.insert(QStringLiteral("type"), QLatin1String(ChatProtocol::kMessage));
    out.insert(QStringLiteral("sender"), sender);
    out.insert(QStringLiteral("text"), text);

    log(QStringLiteral("broadcast received (type=message, sender=%1)").arg(sender));
    const QStringList names = loggedInUsers();
    for (const QString &name : names)
        sendJson(m_userSessions.value(name), out);
}

void ChatServer::handlePrivate(quint64 sessionId, const QJsonObject &object)
{
    const QString sender = m_sessionUsers.value(sessionId);
    if (sender.isEmpty()) {
        sendError(sessionId, QStringLiteral("请先登录再发送消息"));
        return;
    }

    const QString receiver = object.value(QStringLiteral("receiver")).toString().trimmed();
    QString text = object.value(QStringLiteral("text")).toString().trimmed();
    if (receiver.isEmpty()) {
        sendError(sessionId, QStringLiteral("私聊对象不能为空"));
        return;
    }
    if (!m_userSessions.contains(receiver)) {
        sendError(sessionId, QStringLiteral("私聊对象“%1”不在线").arg(receiver));
        return;
    }
    if (text.isEmpty()) {
        sendError(sessionId, QStringLiteral("消息内容不能为空"));
        return;
    }
    if (text.size() > ChatProtocol::kMaxMessageChars) {
        sendError(sessionId, QStringLiteral("消息内容不能超过 %1 个字符").arg(ChatProtocol::kMaxMessageChars));
        return;
    }
    if (text.contains(QLatin1Char('\n')) || text.contains(QLatin1Char('\r'))) {
        sendError(sessionId, QStringLiteral("消息内容不能包含换行"));
        return;
    }

    QJsonObject out;
    out.insert(QStringLiteral("type"), QLatin1String(ChatProtocol::kPrivate));
    out.insert(QStringLiteral("sender"), sender);
    out.insert(QStringLiteral("receiver"), receiver);
    out.insert(QStringLiteral("text"), text);

    log(QStringLiteral("private message received：%1 -> %2").arg(sender, receiver));
    sendJson(m_userSessions.value(receiver), out);
    if (receiver != sender)
        sendJson(sessionId, out);
}

void ChatServer::broadcastNewUser(const QString &username, quint64 exceptSessionId)
{
    QJsonObject out;
    out.insert(QStringLiteral("type"), QLatin1String(ChatProtocol::kNewUser));
    out.insert(QStringLiteral("username"), username);

    log(QStringLiteral("broadcast received (type=newuser, username=%1)").arg(username));
    const QStringList names = loggedInUsers();
    for (const QString &name : names) {
        const quint64 id = m_userSessions.value(name);
        if (id == exceptSessionId)
            continue;
        sendJson(id, out);
    }
}

void ChatServer::broadcastUserList()
{
    if (!m_running)
        return;
    const QStringList names = loggedInUsers();

    QJsonObject out;
    out.insert(QStringLiteral("type"), QLatin1String(ChatProtocol::kUserList));
    out.insert(QStringLiteral("userlist"), QJsonArray::fromStringList(names));

    log(QStringLiteral("broadcast received (type=userlist)"));
    for (const QString &name : names)
        sendJson(m_userSessions.value(name), out);
}

QStringList ChatServer::loggedInUsers() const
{
    QStringList names = m_userSessions.keys();
    names.sort();
    return names;
}

void ChatServer::sendJson(quint64 sessionId, const QJsonObject &object, bool logSending)
{
    ClientSession *session = m_sessions.value(sessionId, nullptr);
    if (!session)
        return;

    const QByteArray line = ChatProtocol::toJsonLine(object);
    if (logSending) {
        QString label = m_sessionUsers.value(sessionId);
        if (label.isEmpty())
            label = QStringLiteral("会话 #%1").arg(sessionId);
        log(QStringLiteral("Sending to %1 - %2").arg(label, QString::fromUtf8(line).trimmed()));
    }
    session->enqueueLine(line);
}

void ChatServer::sendError(quint64 sessionId, const QString &message)
{
    QJsonObject out;
    out.insert(QStringLiteral("type"), QLatin1String(ChatProtocol::kError));
    out.insert(QStringLiteral("message"), message);
    sendJson(sessionId, out);
}

void ChatServer::cleanupSession(quint64 sessionId, const QString &reason)
{
    ClientSession *session = m_sessions.take(sessionId);
    if (!session)
        return;

    const QString username = m_sessionUsers.take(sessionId);
    if (!username.isEmpty()) {
        m_userSessions.remove(username);
        log(QStringLiteral("用户 %1 已退出（%2），在线用户：%3")
                .arg(username, reason, loggedInUsers().join(QStringLiteral(", "))));
        if (m_running)
            broadcastUserList();
    } else {
        log(QStringLiteral("会话 #%1 已结束（%2）").arg(sessionId).arg(reason));
    }

    session->wait(2000);
    session->deleteLater();
}
