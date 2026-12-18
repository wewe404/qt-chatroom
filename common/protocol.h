#ifndef CHATROOM_COMMON_PROTOCOL_H
#define CHATROOM_COMMON_PROTOCOL_H

#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QtGlobal>

// 聊天室通信协议常量与 JSON 行编码辅助。
// 一条消息 = 一个 JSON 对象 + 一个换行符（NDJSON），发送与接收都按行分帧。
namespace ChatProtocol {

inline constexpr quint16 kDefaultPort = 1234;
inline constexpr int kMaxLineBytes = 64 * 1024;      // 单条 JSON 行上限，防止异常客户端占满内存
inline constexpr int kMaxMessageChars = 2000;        // 单条聊天文本上限
inline constexpr int kMaxNickChars = 20;             // 昵称长度上限
inline constexpr int kMaxInFlightMessages = 256;     // 线程池未处理消息上限（QSemaphore 背压）

// 消息类型
inline constexpr char kLogin[] = "login";
inline constexpr char kLogout[] = "logout";
inline constexpr char kMessage[] = "message";
inline constexpr char kPrivate[] = "private";
inline constexpr char kNewUser[] = "newuser";
inline constexpr char kUserList[] = "userlist";
inline constexpr char kError[] = "error";

inline QByteArray toJsonLine(const QJsonObject &object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
}

inline QStringList stringListFromObject(const QJsonObject &object, const char *key)
{
    QStringList result;
    const QJsonArray array = object.value(QLatin1String(key)).toArray();
    result.reserve(array.size());
    for (const QJsonValue &value : array) {
        const QString text = value.toString();
        if (!text.isEmpty())
            result.append(text);
    }
    return result;
}

inline bool isValidNickname(const QString &name)
{
    if (name.isEmpty() || name.size() > kMaxNickChars)
        return false;
    for (const QChar &c : name) {
        if (c.isSpace() || c.category() == QChar::Other_Control)
            return false;
    }
    return true;
}

} // namespace ChatProtocol

#endif // CHATROOM_COMMON_PROTOCOL_H
