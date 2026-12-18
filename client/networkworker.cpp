#include "networkworker.h"
#include "protocol.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QTcpSocket>
#include <QTimer>

NetWorker::NetWorker(QObject *parent)
    : QObject(parent)
    , m_socket(nullptr)
{
}

NetWorker::~NetWorker()
{
    // 析构发生在工作线程（由 QThread::finished -> deleteLater 触发）
    if (m_socket) {
        m_socket->disconnectFromHost();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
}

void NetWorker::doConnect(const QString &host, quint16 port, const QString &nickName)
{
    m_nickName = nickName;
    m_buffer.clear();

    if (!m_socket) {
        m_socket = new QTcpSocket(this);     // 在工作线程中创建，线程归属正确
        connect(m_socket, &QTcpSocket::connected, this, &NetWorker::onConnected);
        connect(m_socket, &QTcpSocket::readyRead, this, &NetWorker::onReadyRead);
        connect(m_socket, &QTcpSocket::disconnected, this, &NetWorker::onDisconnected);
        connect(m_socket, QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::error),
                this, &NetWorker::onSocketError);
    }

    if (m_socket->state() != QAbstractSocket::UnconnectedState)
        m_socket->abort();

    m_socket->connectToHost(host, port);

    // 连接超时保护：3 秒内没连上就明确报错，而不是一直挂着
    QTimer::singleShot(3000, this, [this]() {
        if (m_socket && m_socket->state() != QAbstractSocket::ConnectedState) {
            emit errorText(QStringLiteral("连接服务器超时（3 秒未响应），请检查地址、端口和服务器状态"));
            m_socket->abort();
        }
    });
}

void NetWorker::doSendPublic(const QString &content)
{
    QJsonObject obj = Proto::makeMsg(QStringLiteral("public"));
    obj.insert(QStringLiteral("content"), content);
    sendObject(obj);
}

void NetWorker::doSendPrivate(const QString &to, const QString &content)
{
    QJsonObject obj = Proto::makeMsg(QStringLiteral("private"));
    obj.insert(QStringLiteral("to"), to);
    obj.insert(QStringLiteral("content"), content);
    sendObject(obj);
}

void NetWorker::doDisconnect()
{
    if (m_socket) {
        QJsonObject bye = Proto::makeMsg(QStringLiteral("logout"));
        sendObject(bye);
        m_socket->flush();
        m_socket->disconnectFromHost();
    }
}

void NetWorker::sendObject(const QJsonObject &obj)
{
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState) {
        emit errorText(QStringLiteral("当前未连接到服务器，消息未发送"));
        return;
    }
    m_socket->write(Proto::pack(obj));
    m_socket->flush();
}

void NetWorker::onConnected()
{
    QJsonObject login = Proto::makeMsg(QStringLiteral("login"));
    login.insert(QStringLiteral("name"), m_nickName);
    sendObject(login);
    emit connected();
}

void NetWorker::onReadyRead()
{
    m_buffer += m_socket->readAll();

    int index;
    while ((index = m_buffer.indexOf('\n')) >= 0) {
        const QByteArray frame = m_buffer.left(index);
        m_buffer.remove(0, index + 1);
        if (!frame.trimmed().isEmpty())
            dispatch(frame);
    }
}

void NetWorker::dispatch(const QByteArray &frame)
{
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(frame, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        emit errorText(QStringLiteral("收到无法解析的报文"));
        return;
    }

    const QJsonObject obj = doc.object();
    const QString type = obj.value(QStringLiteral("type")).toString();

    if (type == QLatin1String("login_result")) {
        emit loginResult(obj.value(QStringLiteral("ok")).toBool(),
                         obj.value(QStringLiteral("reason")).toString(),
                         obj.value(QStringLiteral("name")).toString());
    } else if (type == QLatin1String("userlist")) {
        QStringList users;
        const QJsonArray array = obj.value(QStringLiteral("users")).toArray();
        for (const QJsonValue &value : array)
            users.append(value.toString());
        emit userListUpdated(users);
    } else if (type == QLatin1String("public")) {
        emit publicMessage(obj.value(QStringLiteral("from")).toString(),
                           obj.value(QStringLiteral("content")).toString(),
                           obj.value(QStringLiteral("time")).toString());
    } else if (type == QLatin1String("private")) {
        emit privateMessage(obj.value(QStringLiteral("from")).toString(),
                            obj.value(QStringLiteral("to")).toString(),
                            obj.value(QStringLiteral("content")).toString(),
                            obj.value(QStringLiteral("time")).toString());
    } else if (type == QLatin1String("system")) {
        emit systemMessage(obj.value(QStringLiteral("content")).toString());
    } else if (type == QLatin1String("error")) {
        emit errorText(obj.value(QStringLiteral("content")).toString());
    }
}

void NetWorker::onDisconnected()
{
    emit disconnected(QStringLiteral("与服务器的连接已断开"));
}

void NetWorker::onSocketError(QAbstractSocket::SocketError error)
{
    Q_UNUSED(error)
    emit errorText(QStringLiteral("网络错误：%1").arg(m_socket->errorString()));
}