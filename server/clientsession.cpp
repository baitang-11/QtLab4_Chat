#include "clientsession.h"
#include "chatserver.h"
#include "clientregistry.h"
#include "protocol.h"

#include <QAbstractSocket>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QMetaObject>
#include <QMutexLocker>
#include <QTcpSocket>
#include <QThread>

ClientSession::ClientSession(qintptr socketDescriptor,
                             ClientRegistry *registry,
                             QSemaphore *slotQuota,
                             ChatServer *server)
    : m_descriptor(socketDescriptor)
    , m_registry(registry)
    , m_slots(slotQuota)          // 注意：形参不能取名 slots —— slots 是 Qt 关键字宏
    , m_server(server)
    , m_stopFlag(0)
    , m_serverShutdown(0)
    , m_loggedIn(false)
{
    // 生命周期完全交给 QThreadPool：run() 返回后由线程池回收本对象。
    // 因此这里既不能 deleteLater() 自己，也不能在将要销毁时 emit 队列信号。
    setAutoDelete(true);
}

ClientSession::~ClientSession()
{
}

void ClientSession::run()
{
    Proto::trace("sess", "run() 进入 this=%p registry=%p slots=%p server=%p",
                 (void *)this, (void *)m_registry, (void *)m_slots, (void *)m_server);

    QTcpSocket socket;      // 套接字在本工作线程内创建、使用、销毁
    if (!socket.setSocketDescriptor(m_descriptor)) {
        postLog(QStringLiteral("[!] 套接字初始化失败：%1").arg(socket.errorString()));
        m_slots->release(1);
        return;
    }

    m_peer = QStringLiteral("%1:%2")
                 .arg(socket.peerAddress().toString())
                 .arg(socket.peerPort());
    postLog(QStringLiteral("[+] 新连接 %1，工作线程 0x%2")
                .arg(m_peer)
                .arg(QString::number(quintptr(QThread::currentThreadId()), 16)));

    while (m_stopFlag.loadAcquire() == 0) {
        // (1) 先冲刷其他线程投递过来的待发数据
        QByteArray pending;
        {
            QMutexLocker locker(&m_outMutex);
            pending.swap(m_outBuffer);
        }
        if (!pending.isEmpty()) {
            socket.write(pending);
            socket.flush();
        }

        // (2) 最多阻塞 50ms 等待新数据：既能及时分发消息，又能快速响应停止请求
        if (socket.bytesAvailable() == 0) {
            if (!socket.waitForReadyRead(50)) {
                if (socket.state() != QAbstractSocket::ConnectedState)
                    break;                      // 对端已经断开（正常退出或异常掉线）
                continue;                       // 只是超时，继续循环
            }
        }

        m_inBuffer += socket.readAll();

        // (3) 按 '\n' 拆帧，解决 TCP 粘包 / 拆包问题
        int index;
        while ((index = m_inBuffer.indexOf('\n')) >= 0) {
            const QByteArray frame = m_inBuffer.left(index);
            m_inBuffer.remove(0, index + 1);
            if (!frame.trimmed().isEmpty())
                processFrame(frame);
            if (m_stopFlag.loadAcquire() != 0)
                break;
        }
    }

    // 退出前尽力把缓冲区里的数据发完（例如服务器关闭通知）
    QByteArray rest;
    {
        QMutexLocker locker(&m_outMutex);
        rest.swap(m_outBuffer);
    }
    if (!rest.isEmpty()) {
        socket.write(rest);
        socket.flush();
        socket.waitForBytesWritten(300);
    }
    socket.disconnectFromHost();
    if (socket.state() != QAbstractSocket::UnconnectedState)
        socket.waitForDisconnected(500);

    Proto::trace("sess", "run() 进入收尾 this=%p", (void *)this);
    finish();
    Proto::trace("sess", "run() 结束 this=%p，交由线程池回收", (void *)this);
}

void ClientSession::enqueue(const QByteArray &frame)
{
    QMutexLocker locker(&m_outMutex);
    m_outBuffer.append(frame);
}

void ClientSession::requestStop(bool serverShutdown)
{
    if (serverShutdown)
        m_serverShutdown.storeRelease(1);
    m_stopFlag.storeRelease(1);
}

QString ClientSession::userName() const
{
    return m_name;
}

void ClientSession::postLog(const QString &text)
{
    // 跨线程投递：由主线程的 ChatServer 把字符串变成 GUI 信号，
    // 投递事件只持有「值」，不持有本对象指针，因此不会出现悬空。
    QMetaObject::invokeMethod(m_server, "emitLog", Qt::QueuedConnection, Q_ARG(QString, text));
}

void ClientSession::postUserListChanged()
{
    QMetaObject::invokeMethod(m_server, "emitUserListChanged", Qt::QueuedConnection);
}

void ClientSession::processFrame(const QByteArray &frame)
{
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(frame, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        sendError(QStringLiteral("报文解析失败：不是合法的 JSON"));
        postLog(QStringLiteral("[!] %1 报文解析失败：%2").arg(m_peer, error.errorString()));
        return;
    }

    const QJsonObject obj = doc.object();
    const QString type = obj.value(QStringLiteral("type")).toString();

    if (type == QLatin1String("login")) {
        handleLogin(obj);
    } else if (type == QLatin1String("public")) {
        handlePublic(obj);
    } else if (type == QLatin1String("private")) {
        handlePrivate(obj);
    } else if (type == QLatin1String("logout")) {
        postLog(QStringLiteral("[<] %1 主动请求退出").arg(m_name.isEmpty() ? m_peer : m_name));
        m_stopFlag.storeRelease(1);
    } else {
        sendError(QStringLiteral("未知的消息类型：%1").arg(type));
    }
}

void ClientSession::handleLogin(const QJsonObject &obj)
{
    const QString name = obj.value(QStringLiteral("name")).toString().trimmed();

    if (m_loggedIn) {
        sendError(QStringLiteral("已经登录，请勿重复登录"));
        return;
    }
    if (name.isEmpty() || name.size() > Proto::kMaxNameLen) {
        QJsonObject result = Proto::makeMsg(QStringLiteral("login_result"));
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("reason"),
                      QStringLiteral("昵称长度需在 1~%1 个字符之间").arg(Proto::kMaxNameLen));
        sendFrame(Proto::pack(result));
        return;
    }

    QString why;
    if (!m_registry->bindName(this, name, &why)) {
        QJsonObject result = Proto::makeMsg(QStringLiteral("login_result"));
        result.insert(QStringLiteral("ok"), false);
        result.insert(QStringLiteral("reason"), why);
        sendFrame(Proto::pack(result));
        postLog(QStringLiteral("[!] 拒绝昵称 %1：%2").arg(name, why));
        return;
    }

    m_name = name;
    m_loggedIn = true;

    QJsonObject result = Proto::makeMsg(QStringLiteral("login_result"));
    result.insert(QStringLiteral("ok"), true);
    result.insert(QStringLiteral("name"), name);
    sendFrame(Proto::pack(result));

    postLog(QStringLiteral("[>] %1 登录成功（%2），当前在线 %3 人")
                .arg(name, m_peer)
                .arg(m_registry->userNames().size()));

    broadcastUserList();
    broadcastSystem(QStringLiteral("%1 加入了聊天室").arg(name));
    postUserListChanged();          // 通知 GUI 刷新在线列表
}

void ClientSession::handlePublic(const QJsonObject &obj)
{
    if (!m_loggedIn) {
        sendError(QStringLiteral("请先登录再发言"));
        return;
    }
    const QString content = obj.value(QStringLiteral("content")).toString().trimmed();
    if (content.isEmpty())
        return;

    QJsonObject msg = Proto::makeMsg(QStringLiteral("public"));
    msg.insert(QStringLiteral("from"), m_name);
    msg.insert(QStringLiteral("content"), content);
    msg.insert(QStringLiteral("time"), Proto::nowTime());

    // 广播给所有在线用户（包括发送者自己），保证各端显示一致且不重不漏
    m_registry->broadcast(Proto::pack(msg));
    postLog(QStringLiteral("[*] %1 广播：%2").arg(m_name, content));
}

void ClientSession::handlePrivate(const QJsonObject &obj)
{
    if (!m_loggedIn) {
        sendError(QStringLiteral("请先登录再发言"));
        return;
    }
    const QString to = obj.value(QStringLiteral("to")).toString().trimmed();
    const QString content = obj.value(QStringLiteral("content")).toString().trimmed();
    if (to.isEmpty() || content.isEmpty()) {
        sendError(QStringLiteral("私聊需要指定接收者和内容"));
        return;
    }

    QJsonObject msg = Proto::makeMsg(QStringLiteral("private"));
    msg.insert(QStringLiteral("from"), m_name);
    msg.insert(QStringLiteral("to"), to);
    msg.insert(QStringLiteral("content"), content);
    msg.insert(QStringLiteral("time"), Proto::nowTime());

    const bool delivered = m_registry->sendTo(to, Proto::pack(msg));
    if (!delivered) {
        sendError(QStringLiteral("用户 “%1” 不在线，私聊发送失败").arg(to));
        postLog(QStringLiteral("[!] %1 -> %2 私聊失败：对方不在线").arg(m_name, to));
        return;
    }
    // 回显给发送者（若私聊对象就是自己，上面已经发过一次，不需要重复）
    if (to != m_name)
        m_registry->sendTo(m_name, Proto::pack(msg));

    postLog(QStringLiteral("[私聊] %1 -> %2：%3").arg(m_name, to, content));
}

void ClientSession::sendFrame(const QByteArray &frame)
{
    // 只往自己的缓冲区里追加，由 run() 在本线程统一写出
    enqueue(frame);
}

void ClientSession::sendError(const QString &reason)
{
    QJsonObject msg = Proto::makeMsg(QStringLiteral("error"));
    msg.insert(QStringLiteral("content"), reason);
    sendFrame(Proto::pack(msg));
}

void ClientSession::broadcastUserList()
{
    QJsonObject msg = Proto::makeMsg(QStringLiteral("userlist"));
    QJsonArray users;
    const QStringList names = m_registry->userNames();
    for (const QString &n : names)
        users.append(n);
    msg.insert(QStringLiteral("users"), users);
    m_registry->broadcast(Proto::pack(msg));
}

void ClientSession::broadcastSystem(const QString &text)
{
    QJsonObject msg = Proto::makeMsg(QStringLiteral("system"));
    msg.insert(QStringLiteral("content"), text);
    m_registry->broadcast(Proto::pack(msg));
}

void ClientSession::finish()
{
    Proto::trace("sess", "finish() 开始 this=%p slots=%p available=%d",
                 (void *)this, (void *)m_slots, m_slots->available());
    const QString name = m_registry->remove(this);

    if (m_serverShutdown.loadAcquire() == 0) {
        if (!name.isEmpty()) {
            broadcastSystem(QStringLiteral("%1 离开了聊天室").arg(name));
            postLog(QStringLiteral("[<] %1 断开连接，当前在线 %2 人")
                        .arg(name)
                        .arg(m_registry->userNames().size()));
        } else {
            postLog(QStringLiteral("[-] 未登录连接 %1 断开").arg(m_peer));
        }
    }

    broadcastUserList();
    m_slots->release(1);             // 归还连接配额
    Proto::trace("sess", "finish: 配额已归还 this=%p", (void *)this);
    postUserListChanged();           // 主线程据此刷新 GUI 在线列表
}