#ifndef CLIENTREGISTRY_H
#define CLIENTREGISTRY_H

#include <QHash>
#include <QList>
#include <QMutex>
#include <QStringList>

class ClientSession;

/*
 * ClientRegistry —— 在线用户表（线程安全的共享数据）
 * ------------------------------------------------------------------
 * 该对象被服务器主线程和所有工作线程同时访问，内部所有公开方法
 * 都由 QMutex 保护，属于典型的「多线程共享数据结构」。
 * 注意：broadcast()/sendTo() 在锁内只做数据拷贝，真正写套接字留在
 *       各会话线程内完成，避免跨线程直接操作 QTcpSocket。
 */
class ClientRegistry
{
public:
    ClientRegistry();

    void add(ClientSession *session);
    QString remove(ClientSession *session);              // 返回该会话的登录名（未登录返回空串）

    bool bindName(ClientSession *session, const QString &name, QString *error);
    QString nameOf(ClientSession *session) const;

    QStringList userNames() const;                       // 已登录用户昵称（按登录顺序）
    QList<ClientSession *> sessions() const;

    void broadcast(const QByteArray &frame, ClientSession *except = nullptr);
    bool sendTo(const QString &name, const QByteArray &frame);

    // 在锁内通知所有会话退出：只要会话还在表里，就说明它的 run() 还没返回，
    // 对象一定存活，因此不存在“拿着已释放指针”的竞态。
    void requestStopAll(bool serverShutdown);

    int count() const;

private:
    mutable QMutex m_mutex;
    QHash<ClientSession *, QString> m_sessions;          // 会话 -> 登录名（未登录时为空串）
    QStringList m_order;                                 // 保持登录顺序，保证用户列表稳定
};

#endif // CLIENTREGISTRY_H