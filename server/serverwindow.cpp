#include "serverwindow.h"
#include "chatserver.h"
#include "protocol.h"

#include <QCloseEvent>
#include <QColor>
#include <QDateTime>
#include <QFont>
#include <QFontDatabase>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QTextCursor>
#include <QTextEdit>
#include <QVBoxLayout>

ServerWindow::ServerWindow(QWidget *parent)
    : QWidget(parent)
    , m_server(new ChatServer(this))
    , m_running(false)
{
    buildUi();

    connect(m_server, &ChatServer::logLine, this, &ServerWindow::appendLog);
    connect(m_server, &ChatServer::userListChanged, this, &ServerWindow::updateUserList);
}

ServerWindow::~ServerWindow()
{
}

void ServerWindow::buildUi()
{
    setWindowTitle(QStringLiteral("聊天室服务器 —— Qt 多线程聊天室"));
    resize(880, 560);

    setStyleSheet(QStringLiteral(
        "QWidget { background:#f4f6fa; font-family:'Microsoft YaHei'; font-size:13px; }"
        "QGroupBox { background:#ffffff; border:1px solid #dde3ee; border-radius:8px; "
        "            margin-top:12px; padding:10px 8px 8px 8px; font-weight:bold; color:#3b4a63; }"
        "QGroupBox::title { subcontrol-origin:margin; left:12px; padding:0 4px; }"
        "QLineEdit { background:#ffffff; border:1px solid #cfd8e6; border-radius:6px; "
        "            padding:5px 8px; selection-background-color:#2a7ae2; }"
        "QPushButton { background:#2a7ae2; color:#ffffff; border:none; border-radius:6px; "
        "              padding:6px 16px; font-weight:bold; }"
        "QPushButton:hover { background:#1f66c4; }"
        "QPushButton:disabled { background:#c3ccdb; color:#f0f3f8; }"
        "QPushButton#stopButton { background:#e0574c; }"
        "QPushButton#stopButton:hover { background:#c9473d; }"
        "QListWidget { background:#ffffff; border:1px solid #dde3ee; border-radius:6px; padding:4px; }"
        "QTextEdit { background:#12161f; color:#c8d3e3; border:1px solid #263042; "
        "            border-radius:6px; padding:6px; }"));

    // ---------- 顶部：端口 / 启停 / 状态 ----------
    QGroupBox *ctrlBox = new QGroupBox(QStringLiteral("服务器控制"), this);
    m_portEdit = new QLineEdit(QString::number(Proto::kDefaultPort), ctrlBox);
    m_portEdit->setFixedWidth(90);
    m_portEdit->setAlignment(Qt::AlignCenter);

    m_startButton = new QPushButton(QStringLiteral("启动服务器"), ctrlBox);
    m_stopButton = new QPushButton(QStringLiteral("停止服务器"), ctrlBox);
    m_stopButton->setObjectName(QStringLiteral("stopButton"));

    m_stateLabel = new QLabel(QStringLiteral("● 未启动"), ctrlBox);
    m_stateLabel->setStyleSheet(QStringLiteral("color:#b23c32; font-weight:bold;"));

    QHBoxLayout *ctrlLayout = new QHBoxLayout(ctrlBox);
    ctrlLayout->addWidget(new QLabel(QStringLiteral("监听端口："), ctrlBox));
    ctrlLayout->addWidget(m_portEdit);
    ctrlLayout->addSpacing(8);
    ctrlLayout->addWidget(m_startButton);
    ctrlLayout->addWidget(m_stopButton);
    ctrlLayout->addSpacing(16);
    ctrlLayout->addWidget(m_stateLabel);
    ctrlLayout->addStretch();

    // ---------- 中部：在线用户 + 运行日志 ----------
    m_userCountLabel = new QLabel(QStringLiteral("在线用户（0）"), this);
    m_userList = new QListWidget(this);
    m_userList->setMinimumWidth(180);

    QVBoxLayout *userLayout = new QVBoxLayout;
    userLayout->addWidget(m_userCountLabel);
    userLayout->addWidget(m_userList);

    QGroupBox *userBox = new QGroupBox(QStringLiteral("客户端连接"), this);
    userBox->setLayout(userLayout);

    m_logView = new QTextEdit(this);
    m_logView->setReadOnly(true);
    m_logView->setLineWrapMode(QTextEdit::NoWrap);
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSize(9);
    m_logView->setFont(mono);

    QPushButton *clearButton = new QPushButton(QStringLiteral("清空日志"), this);
    clearButton->setStyleSheet(QStringLiteral(
        "QPushButton { background:#6b7a90; } QPushButton:hover { background:#556275; }"));

    QVBoxLayout *logLayout = new QVBoxLayout;
    logLayout->addWidget(m_logView, 1);
    QHBoxLayout *logBottom = new QHBoxLayout;
    logBottom->addStretch();
    logBottom->addWidget(clearButton);
    logLayout->addLayout(logBottom);

    QGroupBox *logBox = new QGroupBox(QStringLiteral("服务器运行日志"), this);
    logBox->setLayout(logLayout);

    QSplitter *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->addWidget(userBox);
    splitter->addWidget(logBox);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes(QList<int>() << 220 << 620);

    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(12, 12, 12, 12);
    mainLayout->addWidget(ctrlBox);
    mainLayout->addWidget(splitter, 1);

    // ---------- 信号 ----------
    connect(m_startButton, &QPushButton::clicked, this, &ServerWindow::onStartClicked);
    connect(m_stopButton, &QPushButton::clicked, this, &ServerWindow::onStopClicked);
    connect(clearButton, &QPushButton::clicked, m_logView, &QTextEdit::clear);

    setRunningState(false);
    appendLog(QStringLiteral("[系统] 服务器已就绪，请设置端口后点击“启动服务器”"));
}

void ServerWindow::autoStart(quint16 port)
{
    // 自动化演示/测试用：等价于用户填好端口并点击“启动服务器”
    m_portEdit->setText(QString::number(port));
    onStartClicked();
}

void ServerWindow::onStartClicked()
{
    bool ok = false;
    const int port = m_portEdit->text().trimmed().toInt(&ok);
    if (!ok || port < 1024 || port > 65535) {
        appendLog(QStringLiteral("[!] 端口号非法，请输入 1024~65535 之间的整数"));
        QMessageBox::warning(this, QStringLiteral("端口错误"),
                             QStringLiteral("请输入 1024~65535 之间的整数端口号。"));
        return;
    }

    QString error;
    if (!m_server->startServer(quint16(port), &error)) {
        appendLog(QStringLiteral("[!] 启动失败：%1").arg(error));
        QMessageBox::critical(this, QStringLiteral("启动失败"),
                              QStringLiteral("无法在端口 %1 上启动服务器：\n%2").arg(port).arg(error));
        setRunningState(false);
        return;
    }
    setRunningState(true, quint16(port));
}

void ServerWindow::onStopClicked()
{
    m_server->stopServer(3000);
    setRunningState(false);
    updateUserList(QStringList());
}

void ServerWindow::setRunningState(bool running, quint16 port)
{
    m_running = running;
    m_startButton->setEnabled(!running);
    m_stopButton->setEnabled(running);
    m_portEdit->setEnabled(!running);

    if (running) {
        m_stateLabel->setText(QStringLiteral("● 监听中 - 端口 %1").arg(port));
        m_stateLabel->setStyleSheet(QStringLiteral("color:#1f9d55; font-weight:bold;"));
    } else {
        m_stateLabel->setText(QStringLiteral("● 未启动"));
        m_stateLabel->setStyleSheet(QStringLiteral("color:#b23c32; font-weight:bold;"));
    }
}

void ServerWindow::appendLog(const QString &line)
{
    // 用纯文本插入，避免日志里的 ">" 等字符被当成 HTML 转义显示
    QTextCursor cursor(m_logView->document());
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(QStringLiteral("[%1] %2\n")
                          .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")))
                          .arg(line));
    m_logView->moveCursor(QTextCursor::End);
}

void ServerWindow::updateUserList(const QStringList &users)
{
    m_userList->clear();
    for (const QString &name : users) {
        QListWidgetItem *item = new QListWidgetItem(QStringLiteral("●  %1").arg(name), m_userList);
        item->setForeground(QColor(QStringLiteral("#1f9d55")));
    }
    m_userCountLabel->setText(QStringLiteral("在线用户（%1）").arg(users.size()));
}

void ServerWindow::closeEvent(QCloseEvent *event)
{
    if (m_running) {
        m_server->stopServer(3000);
        setRunningState(false);
    }
    QWidget::closeEvent(event);
}