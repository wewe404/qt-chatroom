#include "messagetask.h"

#include "chatserver.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QMetaObject>
#include <QSemaphore>

MessageTask::MessageTask(quint64 sessionId, const QString &line, QSemaphore *inFlight,
                         ChatServer *server)
    : m_sessionId(sessionId)
    , m_line(line)
    , m_inFlight(inFlight)
    , m_server(server)
{
}

void MessageTask::run()
{
    // 无论解析成功与否，离开 run() 时都归还一个在途消息许可
    struct Permit {
        QSemaphore *sem;
        ~Permit()
        {
            if (sem)
                sem->release();
        }
    } permit{m_inFlight};

    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(m_line.toUtf8(), &error);

    QJsonObject object;
    QString parseError;
    if (error.error != QJsonParseError::NoError) {
        parseError = error.errorString();
    } else if (!doc.isObject()) {
        parseError = QStringLiteral("顶层必须是 JSON 对象");
    } else {
        object = doc.object();
    }

    ChatServer *server = m_server;
    if (!server)
        return;

    const quint64 id = m_sessionId;
    const QString raw = m_line;
    // 解析结果排队回到主线程：用户表、日志和广播决策都只在主线程执行
    QMetaObject::invokeMethod(server, [server, id, object, parseError, raw]() {
        server->handleParsed(id, object, parseError, raw);
    }, Qt::QueuedConnection);
}
