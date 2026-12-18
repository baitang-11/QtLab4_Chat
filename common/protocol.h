#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QThread>
#include <QTime>

#include <cstdarg>
#include <cstdio>

/*
 * 调试辅助开关：设置环境变量 CHAT_TRACE=1 后，服务器会在 stderr 输出
 * 带线程号的执行轨迹，用于定位并发问题（不影响正常运行的性能）
 */
namespace Proto {

inline bool traceEnabled()
{
    static const bool enabled = !qEnvironmentVariableIsEmpty("CHAT_TRACE");
    return enabled;
}

inline void trace(const char *tag, const char *format, ...)
{
    if (!traceEnabled())
        return;
    char buffer[512];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    fprintf(stderr, "[T %5lu][%s] %s\n",
            (unsigned long)quintptr(QThread::currentThreadId()) % 100000ul, tag, buffer);
    fflush(stderr);
}

} // namespace Proto

/*
 * 通信协议（应用层）
 * ------------------------------------------------------------------
 * 传输方式：TCP 长连接，报文采用「一行一个 JSON 对象」的文本帧格式，
 *           以 '\n'（0x0A）作为帧结束符，便于 QTcpSocket 的粘包/拆包处理。
 *
 * 客户端 -> 服务器：
 *   {"type":"login","name":"Alice"}
 *   {"type":"public","content":"大家好"}
 *   {"type":"private","to":"Bob","content":"悄悄话"}
 *   {"type":"logout"}
 * 服务器 -> 客户端：
 *   {"type":"login_result","ok":true,"name":"Alice","reason":""}
 *   {"type":"userlist","users":["Alice","Bob"]}
 *   {"type":"public","from":"Alice","content":"大家好","time":"10:20:31"}
 *   {"type":"private","from":"Alice","to":"Bob","content":"...","time":"..."}
 *   {"type":"system","content":"Bob 加入了聊天室"}
 *   {"type":"error","content":"请先登录"}
 * ------------------------------------------------------------------
 */

namespace Proto {

const quint16 kDefaultPort = 8888;   // 默认监听端口
const int     kMaxClients  = 16;     // 线程池最大并发连接数
const int     kMaxNameLen  = 12;     // 昵称最大长度

// 把一个 JSON 对象打包成一帧（Compact 格式 + 换行符）
inline QByteArray pack(const QJsonObject &obj)
{
    return QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n';
}

// 构造只有一个 type 字段的报文
inline QJsonObject makeMsg(const QString &type)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), type);
    return obj;
}

inline QString nowTime()
{
    return QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
}

} // namespace Proto

#endif // PROTOCOL_H