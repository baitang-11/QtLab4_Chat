#ifndef NETWORKWORKER_H
#define NETWORKWORKER_H

#include <QAbstractSocket>
#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>

class QTcpSocket;

/*
 * NetWorker —— 客户端网络工作对象（moveToThread 方式的多线程）
 * ------------------------------------------------------------------
 * · 对象本身由 GUI 线程 new 出来，随后 moveToThread(m_thread) 搬进工作线程；
 * · 套接字在 doConnect() 里创建，而 doConnect() 是在工作线程中被调用的，
 *   因此 QTcpSocket 的线程归属就是工作线程，读写都不会跨线程；
 * · GUI 线程通过 QMetaObject::invokeMethod(..., Qt::QueuedConnection) 投递命令，
 *   工作线程通过 signal 把消息送回 GUI，跨线程通信全部走事件循环，界面不阻塞。
 */
class NetWorker : public QObject
{
    Q_OBJECT
public:
    explicit NetWorker(QObject *parent = nullptr);
    ~NetWorker() override;

public slots:
    void doConnect(const QString &host, quint16 port, const QString &nickName);
    void doSendPublic(const QString &content);
    void doSendPrivate(const QString &to, const QString &content);
    void doDisconnect();

signals:
    void connected();
    void loginResult(bool ok, const QString &reason, const QString &name);
    void publicMessage(const QString &from, const QString &content, const QString &time);
    void privateMessage(const QString &from, const QString &to,
                        const QString &content, const QString &time);
    void systemMessage(const QString &content);
    void userListUpdated(const QStringList &users);
    void errorText(const QString &message);
    void disconnected(const QString &reason);

private slots:
    void onConnected();
    void onReadyRead();
    void onDisconnected();
    void onSocketError(QAbstractSocket::SocketError error);

private:
    void dispatch(const QByteArray &frame);
    void sendObject(const QJsonObject &obj);

    QTcpSocket *m_socket;
    QByteArray  m_buffer;
    QString     m_nickName;
};

#endif // NETWORKWORKER_H