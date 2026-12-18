#include "clientwindow.h"
#include "networkworker.h"
#include "protocol.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QColor>
#include <QDateTime>
#include <QFile>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMetaObject>
#include <QPushButton>
#include <QScrollBar>
#include <QSplitter>
#include <QTextBrowser>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

ClientWindow::ClientWindow(QWidget *parent)
    : QWidget(parent)
    , m_thread(new QThread(this))
    , m_net(new NetWorker)          // 无父对象，稍后 moveToThread 交给工作线程
    , m_online(false)
    , m_demoIndex(0)
    , m_demoTimer(new QTimer(this))
{
    buildUi();
    m_demoTimer->setInterval(900);
    connect(m_demoTimer, &QTimer::timeout, this, &ClientWindow::runDemoStep);

    // ---------- 网络对象搬进工作线程 ----------
    m_net->moveToThread(m_thread);
    connect(m_thread, &QThread::finished, m_net, &QObject::deleteLater);

    connect(m_net, &NetWorker::connected, this, &ClientWindow::onConnected);
    connect(m_net, &NetWorker::loginResult, this, &ClientWindow::onLoginResult);
    connect(m_net, &NetWorker::publicMessage, this, &ClientWindow::onPublicMessage);
    connect(m_net, &NetWorker::privateMessage, this, &ClientWindow::onPrivateMessage);
    connect(m_net, &NetWorker::systemMessage, this, &ClientWindow::onSystemMessage);
    connect(m_net, &NetWorker::userListUpdated, this, &ClientWindow::onUserListUpdated);
    connect(m_net, &NetWorker::errorText, this, &ClientWindow::onErrorText);
    connect(m_net, &NetWorker::disconnected, this, &ClientWindow::onDisconnected);

    m_thread->start();

    setOnlineState(false);
    appendNotice(QStringLiteral("尚未连接服务器，请填写昵称后点击“连接”。"));
}

ClientWindow::~ClientWindow()
{
    QMetaObject::invokeMethod(m_net, "doDisconnect", Qt::QueuedConnection);
    m_thread->quit();
    if (!m_thread->wait(3000))
        m_thread->terminate();
}

void ClientWindow::buildUi()
{
    setWindowTitle(QStringLiteral("聊天室客户端 —— Qt 多线程聊天室"));
    resize(920, 600);

    setStyleSheet(QStringLiteral(
        "QWidget { background:#f4f6fa; font-family:'Microsoft YaHei'; font-size:13px; }"
        "QGroupBox { background:#ffffff; border:1px solid #dde3ee; border-radius:8px; "
        "            margin-top:12px; padding:10px 8px 8px 8px; font-weight:bold; color:#3b4a63; }"
        "QGroupBox::title { subcontrol-origin:margin; left:12px; padding:0 4px; }"
        "QLineEdit { background:#ffffff; border:1px solid #cfd8e6; border-radius:6px; padding:5px 8px; }"
        "QLineEdit:focus { border:1px solid #2a7ae2; }"
        "QPushButton { background:#2a7ae2; color:#ffffff; border:none; border-radius:6px; "
        "              padding:6px 16px; font-weight:bold; }"
        "QPushButton:hover { background:#1f66c4; }"
        "QPushButton:disabled { background:#c3ccdb; color:#f0f3f8; }"
        "QPushButton#disconnectButton { background:#6b7a90; }"
        "QPushButton#disconnectButton:hover { background:#556275; }"
        "QListWidget { background:#ffffff; border:1px solid #dde3ee; border-radius:6px; padding:4px; }"
        "QTextBrowser { background:#ffffff; border:1px solid #dde3ee; border-radius:6px; padding:8px; }"
        "QCheckBox { background:transparent; font-weight:normal; color:#4a5568; }"));

    // ---------- 顶部：服务器信息 / 连接状态 ----------
    QGroupBox *connBox = new QGroupBox(QStringLiteral("服务器连接"), this);
    m_hostEdit = new QLineEdit(QStringLiteral("127.0.0.1"), connBox);
    m_hostEdit->setFixedWidth(120);
    m_portEdit = new QLineEdit(QString::number(Proto::kDefaultPort), connBox);
    m_portEdit->setFixedWidth(80);
    m_portEdit->setAlignment(Qt::AlignCenter);
    m_nickEdit = new QLineEdit(QStringLiteral("Alice"), connBox);
    m_nickEdit->setFixedWidth(110);
    m_nickEdit->setMaxLength(Proto::kMaxNameLen);

    m_connectButton = new QPushButton(QStringLiteral("连接"), connBox);
    m_disconnectButton = new QPushButton(QStringLiteral("断开"), connBox);
    m_disconnectButton->setObjectName(QStringLiteral("disconnectButton"));

    m_stateLabel = new QLabel(QStringLiteral("● 未连接"), connBox);
    m_stateLabel->setStyleSheet(QStringLiteral("color:#b23c32; font-weight:bold;"));

    QHBoxLayout *connLayout = new QHBoxLayout(connBox);
    connLayout->addWidget(new QLabel(QStringLiteral("地址："), connBox));
    connLayout->addWidget(m_hostEdit);
    connLayout->addWidget(new QLabel(QStringLiteral("端口："), connBox));
    connLayout->addWidget(m_portEdit);
    connLayout->addWidget(new QLabel(QStringLiteral("昵称："), connBox));
    connLayout->addWidget(m_nickEdit);
    connLayout->addSpacing(8);
    connLayout->addWidget(m_connectButton);
    connLayout->addWidget(m_disconnectButton);
    connLayout->addSpacing(12);
    connLayout->addWidget(m_stateLabel);
    connLayout->addStretch();

    // ---------- 中部：在线用户 + 聊天记录 ----------
    m_userCountLabel = new QLabel(QStringLiteral("在线用户（0）"), this);
    m_userList = new QListWidget(this);
    m_userList->setMinimumWidth(160);

    QVBoxLayout *userLayout = new QVBoxLayout;
    userLayout->addWidget(m_userCountLabel);
    userLayout->addWidget(m_userList);

    QGroupBox *userBox = new QGroupBox(QStringLiteral("在线成员"), this);
    userBox->setLayout(userLayout);

    m_chatView = new QTextBrowser(this);
    m_chatView->setOpenLinks(false);

    QGroupBox *chatBox = new QGroupBox(QStringLiteral("聊天记录"), this);
    QVBoxLayout *chatLayout = new QVBoxLayout;
    chatLayout->addWidget(m_chatView);
    chatBox->setLayout(chatLayout);

    QSplitter *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->addWidget(userBox);
    splitter->addWidget(chatBox);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes(QList<int>() << 200 << 680);

    // ---------- 底部：输入区 ----------
    QGroupBox *inputBox = new QGroupBox(QStringLiteral("发送消息"), this);
    m_privateCheck = new QCheckBox(QStringLiteral("私聊选中用户"), inputBox);
    m_inputEdit = new QLineEdit(inputBox);
    m_inputEdit->setPlaceholderText(QStringLiteral("输入消息后回车或点击“发送”…"));
    m_sendButton = new QPushButton(QStringLiteral("发送"), inputBox);
    m_sendButton->setFixedWidth(90);

    QHBoxLayout *inputLayout = new QHBoxLayout(inputBox);
    inputLayout->addWidget(m_privateCheck);
    inputLayout->addWidget(m_inputEdit, 1);
    inputLayout->addWidget(m_sendButton);

    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(12, 12, 12, 12);
    mainLayout->addWidget(connBox);
    mainLayout->addWidget(splitter, 1);
    mainLayout->addWidget(inputBox);

    // ---------- 信号 ----------
    connect(m_connectButton, &QPushButton::clicked, this, &ClientWindow::onConnectClicked);
    connect(m_disconnectButton, &QPushButton::clicked, this, &ClientWindow::onDisconnectClicked);
    connect(m_sendButton, &QPushButton::clicked, this, &ClientWindow::onSendClicked);
    connect(m_inputEdit, &QLineEdit::returnPressed, this, &ClientWindow::onSendClicked);
    connect(m_privateCheck, &QCheckBox::toggled, [this](bool on) {
        m_inputEdit->setPlaceholderText(on
            ? QStringLiteral("私聊：请先在左侧选择用户，再输入内容…")
            : QStringLiteral("输入消息后回车或点击“发送”…"));
    });
    connect(m_userList, &QListWidget::itemClicked, [this](QListWidgetItem *) {
        if (!m_privateCheck->isChecked())
            m_privateCheck->setChecked(true);
    });
}

void ClientWindow::onConnectClicked()
{
    const QString host = m_hostEdit->text().trimmed();
    const QString nick = m_nickEdit->text().trimmed();
    bool ok = false;
    const int port = m_portEdit->text().trimmed().toInt(&ok);

    if (host.isEmpty() || !ok || port <= 0 || port > 65535) {
        QMessageBox::warning(this, QStringLiteral("参数错误"),
                             QStringLiteral("请检查服务器地址与端口是否正确。"));
        return;
    }
    if (nick.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("昵称不能为空"),
                             QStringLiteral("请先填写一个昵称再连接。"));
        return;
    }

    m_nickName = nick;
    setWindowTitle(QStringLiteral("聊天室客户端 —— %1 —— Qt 多线程聊天室").arg(nick));
    m_stateLabel->setText(QStringLiteral("● 连接中…"));
    m_stateLabel->setStyleSheet(QStringLiteral("color:#d08b15; font-weight:bold;"));
    m_connectButton->setEnabled(false);
    appendNotice(QStringLiteral("正在连接 %1:%2 …").arg(host).arg(port));

    // 跨线程调用：把“连接”这个动作投递到工作线程的事件循环中执行
    QMetaObject::invokeMethod(m_net, [this, host, port, nick]() {
        m_net->doConnect(host, quint16(port), nick);
    }, Qt::QueuedConnection);
}

void ClientWindow::onDisconnectClicked()
{
    QMetaObject::invokeMethod(m_net, "doDisconnect", Qt::QueuedConnection);
    appendNotice(QStringLiteral("已主动断开连接。"));
    setOnlineState(false);
}

void ClientWindow::onSendClicked()
{
    if (!m_online) {
        appendNotice(QStringLiteral("尚未连接到服务器，无法发送消息。"), QStringLiteral("#b23c32"));
        return;
    }
    const QString text = m_inputEdit->text().trimmed();
    if (text.isEmpty())
        return;

    if (m_privateCheck->isChecked()) {
        QListWidgetItem *item = m_userList->currentItem();
        if (!item) {
            appendNotice(QStringLiteral("请先在左侧列表中选择私聊对象。"), QStringLiteral("#b23c32"));
            return;
        }
        const QString to = item->text().section(QStringLiteral("  "), 1).trimmed();
        if (to == m_nickName) {
            appendNotice(QStringLiteral("不能给自己发私聊。"), QStringLiteral("#b23c32"));
            return;
        }
        QMetaObject::invokeMethod(m_net, [this, to, text]() {
            m_net->doSendPrivate(to, text);
        }, Qt::QueuedConnection);
    } else {
        QMetaObject::invokeMethod(m_net, [this, text]() {
            m_net->doSendPublic(text);
        }, Qt::QueuedConnection);
    }
    m_inputEdit->clear();
}

void ClientWindow::onConnected()
{
    m_stateLabel->setText(QStringLiteral("● 已连接，正在登录…"));
}

void ClientWindow::onLoginResult(bool ok, const QString &reason, const QString &name)
{
    if (ok) {
        m_nickName = name;
        setOnlineState(true);
        appendNotice(QStringLiteral("登录成功，欢迎 %1！").arg(name), QStringLiteral("#1f9d55"));
        startDemoPlayback();
    } else {
        setOnlineState(false);
        appendNotice(QStringLiteral("登录失败：%1").arg(reason), QStringLiteral("#b23c32"));
        QMessageBox::warning(this, QStringLiteral("登录失败"), reason);
        QMetaObject::invokeMethod(m_net, "doDisconnect", Qt::QueuedConnection);
    }
}

void ClientWindow::onPublicMessage(const QString &from, const QString &content, const QString &time)
{
    const QString html = (from == m_nickName)
        ? QStringLiteral("<span style='color:#9aa4b5;'>[%1]</span> "
                         "<b style='color:#1f9d55;'>我</b>：%2")
              .arg(time, content.toHtmlEscaped())
        : QStringLiteral("<span style='color:#9aa4b5;'>[%1]</span> "
                         "<b style='color:#2a7ae2;'>%2</b>：%3")
              .arg(time, from.toHtmlEscaped(), content.toHtmlEscaped());
    appendChatLine(html);
}

void ClientWindow::onPrivateMessage(const QString &from, const QString &to,
                                    const QString &content, const QString &time)
{
    QString html;
    if (to == m_nickName) {
        html = QStringLiteral("<span style='color:#9aa4b5;'>[%1]</span> "
                              "<b style='color:#8e44ad;'>%2 → 我（私聊）</b>：%3")
                   .arg(time, from.toHtmlEscaped(), content.toHtmlEscaped());
    } else if (from == m_nickName) {
        html = QStringLiteral("<span style='color:#9aa4b5;'>[%1]</span> "
                              "<b style='color:#8e44ad;'>我 → %2（私聊）</b>：%3")
                   .arg(time, to.toHtmlEscaped(), content.toHtmlEscaped());
    } else {
        html = QStringLiteral("<span style='color:#9aa4b5;'>[%1]</span> "
                              "<b style='color:#8e44ad;'>%2 → %3 私聊</b>：%4")
                   .arg(time, from.toHtmlEscaped(), to.toHtmlEscaped(), content.toHtmlEscaped());
    }
    appendChatLine(html);
}

void ClientWindow::onSystemMessage(const QString &content)
{
    appendNotice(content);
}

void ClientWindow::onUserListUpdated(const QStringList &users)
{
    const QString current = m_userList->currentItem()
        ? m_userList->currentItem()->text().section(QStringLiteral("  "), 1).trimmed()
        : QString();

    m_userList->clear();
    for (const QString &name : users) {
        QListWidgetItem *item = new QListWidgetItem(QStringLiteral("●  %1").arg(name), m_userList);
        if (name == m_nickName)
            item->setForeground(QColor(QStringLiteral("#1f9d55")));
        else
            item->setForeground(QColor(QStringLiteral("#2a7ae2")));
        if (name == current)
            m_userList->setCurrentItem(item);      // 保持用户列表的选中项
    }
    m_userCountLabel->setText(QStringLiteral("在线用户（%1）").arg(users.size()));
}

void ClientWindow::onErrorText(const QString &message)
{
    appendNotice(message, QStringLiteral("#b23c32"));
    m_stateLabel->setText(QStringLiteral("● 未连接"));
    m_stateLabel->setStyleSheet(QStringLiteral("color:#b23c32; font-weight:bold;"));
}

void ClientWindow::onDisconnected(const QString &reason)
{
    setOnlineState(false);
    appendNotice(QStringLiteral("%1，请检查服务器是否关闭后重新连接。").arg(reason),
                 QStringLiteral("#b23c32"));
}

void ClientWindow::setOnlineState(bool online)
{
    m_online = online;
    m_connectButton->setEnabled(!online);
    m_disconnectButton->setEnabled(online);
    m_sendButton->setEnabled(online);
    m_inputEdit->setEnabled(online);
    m_hostEdit->setEnabled(!online);
    m_portEdit->setEnabled(!online);
    m_nickEdit->setEnabled(!online);

    if (online) {
        m_stateLabel->setText(QStringLiteral("● 已连接（在线）"));
        m_stateLabel->setStyleSheet(QStringLiteral("color:#1f9d55; font-weight:bold;"));
    } else {
        m_stateLabel->setText(QStringLiteral("● 未连接"));
        m_stateLabel->setStyleSheet(QStringLiteral("color:#b23c32; font-weight:bold;"));
        m_userList->clear();
        m_userCountLabel->setText(QStringLiteral("在线用户（0）"));
    }
}

void ClientWindow::appendChatLine(const QString &html)
{
    m_chatView->append(html);
    m_chatView->verticalScrollBar()->setValue(m_chatView->verticalScrollBar()->maximum());
}

void ClientWindow::appendNotice(const QString &text, const QString &color)
{
    const QString html = QStringLiteral("<span style='color:%1;'>—— %2</span>")
                             .arg(color, text.toHtmlEscaped());
    appendChatLine(html);
}

void ClientWindow::startAutoConnect(const QString &host, quint16 port, const QString &nickName)
{
    m_hostEdit->setText(host);
    m_portEdit->setText(QString::number(port));
    m_nickEdit->setText(nickName);
    m_nickName = nickName;
    setWindowTitle(QStringLiteral("聊天室客户端 —— %1 —— Qt 多线程聊天室").arg(nickName));
    onConnectClicked();
}

void ClientWindow::loadDemoScript(const QString &filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    QTextStream stream(&file);
    stream.setCodec("UTF-8");
    while (!stream.atEnd()) {
        const QString line = stream.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        m_demoCommands.append(line);
    }
    file.close();
}

void ClientWindow::startDemoPlayback()
{
    if (m_demoCommands.isEmpty())
        return;
    m_demoIndex = 0;
    // 脚本第一拍稍作延迟，让“登录成功”先显示出来
    QTimer::singleShot(1200, this, [this]() { m_demoTimer->start(); });
}

void ClientWindow::runDemoStep()
{
    if (m_demoIndex >= m_demoCommands.size()) {
        m_demoTimer->stop();
        return;
    }

    const QString command = m_demoCommands.at(m_demoIndex++).trimmed();

    if (command.startsWith(QLatin1String("say "))) {
        const QString text = command.mid(4);
        QMetaObject::invokeMethod(m_net, [this, text]() {
            m_net->doSendPublic(text);
        }, Qt::QueuedConnection);
    } else if (command.startsWith(QLatin1String("private "))) {
        const QString rest = command.mid(8);
        const int space = rest.indexOf(QLatin1Char(' '));
        if (space > 0) {
            const QString to = rest.left(space);
            const QString text = rest.mid(space + 1);
            QMetaObject::invokeMethod(m_net, [this, to, text]() {
                m_net->doSendPrivate(to, text);
            }, Qt::QueuedConnection);
        }
    } else if (command == QLatin1String("disconnect")) {
        m_demoTimer->stop();
        onDisconnectClicked();
    } else if (command == QLatin1String("connect")) {
        onConnectClicked();      // 用于“服务器关闭后重连”场景的自动化演示
    }
    // "wait" 及其它命令：什么都不做，仅消耗一拍时间
}

void ClientWindow::closeEvent(QCloseEvent *event)
{
    QMetaObject::invokeMethod(m_net, "doDisconnect", Qt::QueuedConnection);
    m_thread->quit();
    m_thread->wait(1500);
    QWidget::closeEvent(event);
}