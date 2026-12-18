#ifndef CHATSERVER_H
#define CHATSERVER_H

#include <QFile>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QSemaphore>
#include <QStringList>
#include <QTcpServer>
#include <QThreadPool>

class ClientSession;

// 自定义 QTcpServer：把 accept 得到的原始 socket 描述符交给会话线程，
// QTcpSocket 在会话线程内创建，保证一个 socket 只属于一个线程。
class ChatTcpServer : public QTcpServer
{
    Q_OBJECT
public:
    explicit ChatTcpServer(QObject *parent = nullptr);

signals:
    void descriptorReceived(qintptr socketDescriptor);

protected:
    void incomingConnection(qintptr socketDescriptor) override;
};

class ChatServer : public QObject
{
    Q_OBJECT
public:
    explicit ChatServer(QObject *parent = nullptr);
    ~ChatServer() override;

    void setLogFilePath(const QString &path);
    QString logFilePath() const;
    bool isRunning() const;
    quint16 port() const;
    QString lastError() const;

    // 由线程池中的 MessageTask 排队调用（主线程执行）。
    void handleParsed(quint64 sessionId, const QJsonObject &object,
                      const QString &parseError, const QString &rawLine);

public slots:
    bool startServer(quint16 port);
    void stopServer();

signals:
    void logMessage(const QString &line);
    void runningChanged(bool running);

private slots:
    void onDescriptorReceived(qintptr descriptor);
    void onLineReceived(quint64 sessionId, const QString &line);
    void onSessionError(quint64 sessionId, const QString &message);
    void onSessionEnded(quint64 sessionId, const QString &reason);

private:
    void log(const QString &text);
    void sendJson(quint64 sessionId, const QJsonObject &object, bool logSending = true);
    void sendError(quint64 sessionId, const QString &message);
    void broadcastUserList();
    void broadcastNewUser(const QString &username, quint64 exceptSessionId);
    QStringList loggedInUsers() const;
    void cleanupSession(quint64 sessionId, const QString &reason);
    void handleLogin(quint64 sessionId, const QJsonObject &object);
    void handleMessage(quint64 sessionId, const QJsonObject &object);
    void handlePrivate(quint64 sessionId, const QJsonObject &object);
    void handleLogout(quint64 sessionId);
    void handleJsonError(quint64 sessionId, const QString &error);

    ChatTcpServer *m_tcpServer = nullptr;
    QHash<quint64, ClientSession *> m_sessions;   // 全部连接
    QHash<QString, quint64> m_userSessions;       // 已登录用户 -> 会话
    QHash<quint64, QString> m_sessionUsers;       // 会话 -> 已登录用户名
    QThreadPool m_pool;                           // 消息解析线程池
    QSemaphore m_inFlight;                        // 未处理消息许可（背压）
    QFile m_logFile;
    QString m_logFilePath;
    QString m_lastError;
    quint64 m_nextSessionId = 0;
    quint16 m_port = 0;
    bool m_running = false;
};

#endif // CHATSERVER_H
