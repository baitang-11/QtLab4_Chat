#include "chatserver.h"
#include "clientsession.h"
#include "protocol.h"

#include <QHostAddress>
#include <QJsonObject>
#include <QTcpSocket>
#include <QThread>

ChatServer::ChatServer(QObject *parent)
    : QTcpServer(parent)
    , m_slots(Proto::kMaxClients)
{
    m_pool.setMaxThreadCount(Proto::kMaxClients);   // 线程池大小 = 最大并发连接数
    m_pool.setExpiryTimeout(30000);                 // 空闲线程 30s 回收
}

bool ChatServer::startServer(quint16 port, QString *error)
{
    if (isListening()) {
        if (error)
            *error = QStringLiteral("服务器已经在运行中");
        return false;
    }
    if (!listen(QHostAddress::Any, port)) {
        if (error)
            *error = errorString();
        emit logLine(QStringLiteral("[!] 监听端口 %1 失败：%2").arg(port).arg(errorString()));
        return false;
    }
    emit logLine(QStringLiteral("[系统] 服务器启动成功，监听 0.0.0.0:%1，线程池上限 %2")
                     .arg(port)
                     .arg(Proto::kMaxClients));
    return true;
}

void ChatServer::stopServer(int timeoutMs)
{
    if (!isListening())
        return;

    close();    // 先停止 accept，避免停机过程中还有新连接进来

    const int active = activeSessionCount();
    emit logLine(QStringLiteral("[系统] 正在停止服务器，通知 %1 个连接断开").arg(active));

    QJsonObject bye = Proto::makeMsg(QStringLiteral("system"));
    bye.insert(QStringLiteral("content"), QStringLiteral("服务器已关闭，连接即将断开"));
    m_registry.broadcast(Proto::pack(bye));
    m_registry.requestStopAll(true);

    // QSemaphore 收配额：所有会话线程 release 完毕后 tryAcquire 才会成功
    const bool allQuit = m_slots.tryAcquire(Proto::kMaxClients, timeoutMs);
    if (allQuit) {
        m_slots.release(Proto::kMaxClients);
        emit logLine(QStringLiteral("[系统] 全部会话线程已安全退出"));
    } else {
        emit logLine(QStringLiteral("[警告] 超时仍有会话未退出，强制结束线程池"));
        m_pool.clear();
    }
    m_pool.waitForDone(1000);
    emit logLine(QStringLiteral("[系统] 服务器已停止，端口已释放"));
}

void ChatServer::incomingConnection(qintptr socketDescriptor)
{
    // 并发上限保护：线程池满员时礼貌拒绝，而不是无限制地创建线程
    if (!m_slots.tryAcquire(1)) {
        QTcpSocket reject;
        if (reject.setSocketDescriptor(socketDescriptor)) {
            QJsonObject msg = Proto::makeMsg(QStringLiteral("error"));
            msg.insert(QStringLiteral("content"), QStringLiteral("服务器并发已满，请稍后重试"));
            reject.write(Proto::pack(msg));
            reject.flush();
            reject.waitForBytesWritten(300);
            reject.disconnectFromHost();
            reject.waitForDisconnected(300);
        }
        emit logLine(QStringLiteral("[拒绝] 并发连接已达上限 %1").arg(Proto::kMaxClients));
        return;
    }

    ClientSession *session = new ClientSession(socketDescriptor, &m_registry, &m_slots, this);
    Proto::trace("srv", "创建会话 %p，registry=%p slots=%p server=%p",
                 (void *)session, (void *)&m_registry, (void *)&m_slots, (void *)this);
    m_registry.add(session);            // 先登记，未登录时昵称为空

    m_pool.start(session);          // 交给线程池，run() 在工作线程执行
    emit logLine(QStringLiteral("[系统] 线程池活动线程 %1 / %2")
                     .arg(m_pool.activeThreadCount())
                     .arg(m_pool.maxThreadCount()));
}