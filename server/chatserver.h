#ifndef CHATSERVER_H
#define CHATSERVER_H

#include <QSemaphore>
#include <QStringList>
#include <QTcpServer>
#include <QThreadPool>

#include "clientregistry.h"
#include "protocol.h"

/*
 * ChatServer —— 监听、接入、分发
 * ------------------------------------------------------------------
 * 线程模型：
 *   · ChatServer 与 QTcpServer 生活在 GUI 主线程，只负责 accept；
 *   · 每 accept 到一个连接就生成一个 ClientSession（QRunnable），
 *     交给 QThreadPool 的工作线程执行，连接上的所有 I/O 都在该线程完成；
 *   · m_slots 是 QSemaphore，充当「连接配额 / 信号量」：
 *       - tryAcquire(1) 失败说明并发已满，直接拒绝新连接；
 *       - 关闭服务器时 tryAcquire(kMaxClients) 一次性收齐全部配额，
 *         等价于等待所有会话线程安全退出，实现优雅停机。
 */
class ChatServer : public QTcpServer
{
    Q_OBJECT
public:
    explicit ChatServer(QObject *parent = nullptr);

    bool startServer(quint16 port, QString *error);
    void stopServer(int timeoutMs = 3000);
    bool isRunning() const { return isListening(); }

    QStringList onlineUsers() const { return m_registry.userNames(); }
    int activeSessionCount() const { return Proto::kMaxClients - m_slots.available(); }

signals:
    void logLine(const QString &line);
    void userListChanged(const QStringList &users);

public slots:
    // 供工作线程跨线程投递使用（QMetaObject::invokeMethod + 队列连接）
    void emitLog(const QString &line) { emit logLine(line); }
    void emitUserListChanged() { emit userListChanged(m_registry.userNames()); }

protected:
    void incomingConnection(qintptr socketDescriptor) override;

private:
    QThreadPool     m_pool;
    QSemaphore      m_slots;
    ClientRegistry  m_registry;
};

#endif // CHATSERVER_H