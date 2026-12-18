#ifndef MESSAGETASK_H
#define MESSAGETASK_H

#include <QRunnable>
#include <QString>
#include <QtGlobal>

class ChatServer;
class QSemaphore;

// 线程池任务：在工作线程中解析一条入站 JSON，
// 解析结果通过 QueuedConnection 回到主线程的 ChatServer::handleParsed。
class MessageTask : public QRunnable
{
public:
    MessageTask(quint64 sessionId, const QString &line, QSemaphore *inFlight, ChatServer *server);
    void run() override;

private:
    quint64 m_sessionId;
    QString m_line;
    QSemaphore *m_inFlight = nullptr;
    ChatServer *m_server = nullptr;
};

#endif // MESSAGETASK_H
