#include "clientregistry.h"
#include "clientsession.h"
#include "protocol.h"

#include <QMutexLocker>

ClientRegistry::ClientRegistry()
{
}

void ClientRegistry::add(ClientSession *session)
{
    QMutexLocker locker(&m_mutex);
    m_sessions.insert(session, QString());
}

QString ClientRegistry::remove(ClientSession *session)
{
    QString name;
    {
        QMutexLocker locker(&m_mutex);
        name = m_sessions.value(session);
        m_sessions.remove(session);
        m_order.removeAll(name);
    }
    return name;
}

bool ClientRegistry::bindName(ClientSession *session, const QString &name, QString *error)
{
    QMutexLocker locker(&m_mutex);

    if (!m_sessions.contains(session))
        return false;

    if (m_sessions.values().contains(name)) {
        if (error)
            *error = QStringLiteral("昵称“%1”已被占用").arg(name);
        return false;
    }

    m_sessions.insert(session, name);
    m_order.append(name);
    return true;
}

QString ClientRegistry::nameOf(ClientSession *session) const
{
    QMutexLocker locker(&m_mutex);
    return m_sessions.value(session);
}

QStringList ClientRegistry::userNames() const
{
    QMutexLocker locker(&m_mutex);
    QStringList list;
    for (const QString &name : m_order) {
        if (!name.isEmpty())
            list.append(name);
    }
    return list;
}

QList<ClientSession *> ClientRegistry::sessions() const
{
    QMutexLocker locker(&m_mutex);
    return m_sessions.keys();
}

void ClientRegistry::broadcast(const QByteArray &frame, ClientSession *except)
{
    // 全程持锁：enqueue() 只做一次内存拷贝，不涉及 I/O，临界区很短。
    // 这样能保证“表里的会话指针一定存活”，避免会话线程刚好退出时的竞态。
    QMutexLocker locker(&m_mutex);
    for (auto it = m_sessions.constBegin(); it != m_sessions.constEnd(); ++it) {
        if (it.key() == except)
            continue;
        it.key()->enqueue(frame);
    }
}

bool ClientRegistry::sendTo(const QString &name, const QByteArray &frame)
{
    QMutexLocker locker(&m_mutex);
    for (auto it = m_sessions.constBegin(); it != m_sessions.constEnd(); ++it) {
        if (!name.isEmpty() && it.value() == name) {
            it.key()->enqueue(frame);
            return true;
        }
    }
    return false;
}

void ClientRegistry::requestStopAll(bool serverShutdown)
{
    QMutexLocker locker(&m_mutex);
    for (auto it = m_sessions.constBegin(); it != m_sessions.constEnd(); ++it)
        it.key()->requestStop(serverShutdown);
}

int ClientRegistry::count() const
{
    QMutexLocker locker(&m_mutex);
    return m_sessions.size();
}