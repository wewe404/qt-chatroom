#include "clientsession.h"

#include "protocol.h"

#include <QMutexLocker>
#include <QSemaphore>
#include <QTcpSocket>

ClientSession::ClientSession(qintptr socketDescriptor, quint64 sessionId,
                             QSemaphore *inFlight, QObject *parent)
    : QThread(parent)
    , m_socketDescriptor(socketDescriptor)
    , m_sessionId(sessionId)
    , m_inFlight(inFlight)
{
}

ClientSession::~ClientSession()
{
    if (isRunning()) {
        requestStop(QStringLiteral("析构"));
        wait(3000);
    }
}

void ClientSession::enqueueLine(const QByteArray &line)
{
    QMutexLocker locker(&m_queueMutex);
    if (m_stopping.loadAcquire())
        return;
    m_outgoing.enqueue(line);
}

void ClientSession::requestStop(const QString &reason)
{
    {
        QMutexLocker locker(&m_reasonMutex);
        if (m_stopReason.isEmpty())
            m_stopReason = reason;
    }
    m_stopping.storeRelease(1);
}

QString ClientSession::stopReason() const
{
    QMutexLocker locker(&m_reasonMutex);
    return m_stopReason.isEmpty() ? QStringLiteral("服务器停止") : m_stopReason;
}

void ClientSession::drainOutgoing(QTcpSocket &socket)
{
    QByteArray chunk;
    {
        QMutexLocker locker(&m_queueMutex);
        while (!m_outgoing.isEmpty()) {
            chunk += m_outgoing.dequeue();
            if (chunk.size() >= 64 * 1024)
                break;
        }
    }
    if (chunk.isEmpty() || socket.state() != QAbstractSocket::ConnectedState)
        return;

    if (socket.write(chunk) < 0)
        return;
    while (socket.bytesToWrite() > 0) {
        if (!socket.waitForBytesWritten(100))
            break;
    }
}

void ClientSession::run()
{
    QTcpSocket socket;
    if (!socket.setSocketDescriptor(m_socketDescriptor)) {
        emit sessionError(m_sessionId, QStringLiteral("无法接管连接：%1").arg(socket.errorString()));
        emit sessionEnded(m_sessionId, QStringLiteral("套接字初始化失败"));
        return;
    }
    socket.setSocketOption(QAbstractSocket::LowDelayOption, 1);

    QByteArray buffer;
    bool abort = false;
    QString reason = QStringLiteral("对端关闭连接");

    while (!m_stopping.loadAcquire() && !abort) {
        // 1. 先把主线程投递的发送队列写出去
        drainOutgoing(socket);

        // 2. 检查连接状态
        if (socket.state() != QAbstractSocket::ConnectedState) {
            reason = QStringLiteral("连接已断开（%1）").arg(socket.errorString());
            break;
        }

        // 3. 没有可读数据时最多阻塞等待 20ms，兼顾发送队列和停止请求
        if (socket.bytesAvailable() == 0) {
            const bool ready = socket.waitForReadyRead(20);
            if (!ready) {
                if (socket.error() != QAbstractSocket::SocketTimeoutError
                    && socket.state() != QAbstractSocket::ConnectedState) {
                    reason = QStringLiteral("连接已断开（%1）").arg(socket.errorString());
                    break;
                }
                continue;
            }
        }

        buffer += socket.readAll();

        // 4. 按行分帧，一行一条 JSON
        while (!m_stopping.loadAcquire()) {
            const int newline = buffer.indexOf('\n');
            if (newline < 0)
                break;
            QByteArray line = buffer.left(newline);
            buffer.remove(0, newline + 1);
            line = line.trimmed();
            if (line.isEmpty())
                continue;

            if (line.size() > ChatProtocol::kMaxLineBytes) {
                emit sessionError(m_sessionId,
                                  QStringLiteral("消息超过 %1 字节限制").arg(ChatProtocol::kMaxLineBytes));
                abort = true;
                reason = QStringLiteral("消息过长");
                break;
            }

            // 取得一个“在途消息”许可，消息过多时让本会话线程等待（背压）
            bool acquired = false;
            while (!m_stopping.loadAcquire()) {
                if (!m_inFlight) {
                    acquired = true;
                    break;
                }
                if (m_inFlight->tryAcquire(1, 25)) {
                    acquired = true;
                    break;
                }
            }
            if (!acquired) {
                reason = stopReason();
                break;
            }
            if (m_stopping.loadAcquire()) {
                if (m_inFlight)
                    m_inFlight->release();
                reason = stopReason();
                break;
            }
            emit lineReceived(m_sessionId, QString::fromUtf8(line));
        }

        // 5. 没有换行且缓冲已经超限：视为协议错误
        if (!abort && buffer.size() > ChatProtocol::kMaxLineBytes) {
            emit sessionError(m_sessionId,
                              QStringLiteral("消息超过 %1 字节限制").arg(ChatProtocol::kMaxLineBytes));
            abort = true;
            reason = QStringLiteral("消息过长");
        }
    }

    if (m_stopping.loadAcquire())
        reason = stopReason();

    if (socket.state() == QAbstractSocket::ConnectedState) {
        socket.disconnectFromHost();
        if (socket.state() != QAbstractSocket::UnconnectedState)
            socket.waitForDisconnected(300);
    }
    socket.abort();

    emit sessionEnded(m_sessionId, reason);
}
