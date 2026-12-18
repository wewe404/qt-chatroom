#ifndef CLIENTSESSION_H
#define CLIENTSESSION_H

#include <QAtomicInt>
#include <QByteArray>
#include <QMutex>
#include <QQueue>
#include <QString>
#include <QThread>

class QTcpSocket;
class QSemaphore;

// 每个客户端连接一个会话线程：
// - 在线程内用 setSocketDescriptor 创建 QTcpSocket；
// - 阻塞式 waitForReadyRead 按行读取 JSON；
// - 发送队列由 QMutex 保护，只有本线程可以写 socket。
class ClientSession : public QThread
{
    Q_OBJECT
public:
    ClientSession(qintptr socketDescriptor, quint64 sessionId, QSemaphore *inFlight,
                  QObject *parent = nullptr);
    ~ClientSession() override;

    quint64 sessionId() const { return m_sessionId; }

    // 主线程调用：把一条待发送的数据放入线程安全队列。
    void enqueueLine(const QByteArray &line);
    // 主线程调用：请求会话线程结束。
    void requestStop(const QString &reason);

signals:
    void lineReceived(quint64 sessionId, const QString &line);
    void sessionError(quint64 sessionId, const QString &message);
    void sessionEnded(quint64 sessionId, const QString &reason);

protected:
    void run() override;

private:
    void drainOutgoing(QTcpSocket &socket);
    QString stopReason() const;

    qintptr m_socketDescriptor;
    quint64 m_sessionId;
    QSemaphore *m_inFlight = nullptr;
    QMutex m_queueMutex;
    QQueue<QByteArray> m_outgoing;
    mutable QMutex m_reasonMutex;
    QString m_stopReason;
    QAtomicInt m_stopping;
};

#endif // CLIENTSESSION_H
