#ifndef CLIENTSESSION_H
#define CLIENTSESSION_H

#include <QAtomicInt>
#include <QByteArray>
#include <QJsonObject>
#include <QMutex>
#include <QRunnable>
#include <QSemaphore>
#include <QString>

class ChatServer;
class ClientRegistry;

/*
 * ClientSession —— 一个客户端连接对应一个线程池任务
 * ------------------------------------------------------------------
 * 线程归属：
 *   · 本类刻意只继承 QRunnable（不继承 QObject、不发任何信号），
 *     因为它的生命周期由 QThreadPool 管理：run() 返回后线程池会立即
 *     delete 它。若在这样一个“马上要消失的对象”上 emit 队列信号，
 *     主线程稍后处理该事件时会拿到已经释放的 sender，属于典型的
 *     use-after-free（实验中真实踩到过 0xC0000005）。
 *   · run() 由 QThreadPool 的工作线程调用，QTcpSocket 就在这个工作线程
 *     里创建、读写、销毁，不存在跨线程操作套接字的问题。
 * 跨线程通信：
 *   · 日志/用户列表变化 -> QMetaObject::invokeMethod(m_server, 队列连接)，
 *     由主线程的 ChatServer 转发成 GUI 信号；
 *   · 其他线程要给本客户端发消息 -> enqueue()，写进 QMutex 保护的
 *     发送缓冲区，本线程在循环里取出并 write，套接字始终只被本线程碰。
 */
class ClientSession : public QRunnable
{
public:
    ClientSession(qintptr socketDescriptor,
                  ClientRegistry *registry,
                  QSemaphore *slots,
                  ChatServer *server);
    ~ClientSession() override;

    void run() override;                         // 工作线程入口

    void enqueue(const QByteArray &frame);       // 任意线程可调用，线程安全
    void requestStop(bool serverShutdown = false);

    QString userName() const;
    QString peerAddress() const { return m_peer; }

private:
    void processFrame(const QByteArray &frame);
    void handleLogin(const QJsonObject &obj);
    void handlePublic(const QJsonObject &obj);
    void handlePrivate(const QJsonObject &obj);
    void sendFrame(const QByteArray &frame);     // 仅在本线程内调用
    void sendError(const QString &reason);
    void broadcastUserList();
    void broadcastSystem(const QString &text);
    void finish();                               // 收尾：注销、释放信号量、通知 GUI

    void postLog(const QString &text);           // 跨线程投递日志到主线程
    void postUserListChanged();                  // 跨线程通知 GUI 刷新列表

    qintptr          m_descriptor;
    ClientRegistry  *m_registry;
    QSemaphore      *m_slots;                    // 连接配额，收尾时 release(1)
    ChatServer      *m_server;                   // 仅用于向主线程投递消息

    mutable QMutex   m_outMutex;
    QByteArray       m_outBuffer;                // 待发送字节（跨线程投递）

    QAtomicInt       m_stopFlag;                 // 0：继续运行；1：请求退出
    QAtomicInt       m_serverShutdown;

    QByteArray       m_inBuffer;                 // 仅本线程访问，无需加锁
    QString          m_name;
    QString          m_peer;
    bool             m_loggedIn;
};

#endif // CLIENTSESSION_H