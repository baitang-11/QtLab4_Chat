#ifndef CLIENTWINDOW_H
#define CLIENTWINDOW_H

#include <QStringList>
#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTextBrowser;
class QThread;
class QTimer;
class NetWorker;

class ClientWindow : public QWidget
{
    Q_OBJECT
public:
    explicit ClientWindow(QWidget *parent = nullptr);
    ~ClientWindow() override;

    // 供自动化测试/演示使用：自动填写连接参数、按脚本发送消息
    void startAutoConnect(const QString &host, quint16 port, const QString &nickName);
    void loadDemoScript(const QString &filePath);

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onConnectClicked();
    void onDisconnectClicked();
    void onSendClicked();

    void onConnected();
    void onLoginResult(bool ok, const QString &reason, const QString &name);
    void onPublicMessage(const QString &from, const QString &content, const QString &time);
    void onPrivateMessage(const QString &from, const QString &to,
                          const QString &content, const QString &time);
    void onSystemMessage(const QString &content);
    void onUserListUpdated(const QStringList &users);
    void onErrorText(const QString &message);
    void onDisconnected(const QString &reason);

private:
    void buildUi();
    void setOnlineState(bool online);
    void appendChatLine(const QString &html);
    void appendNotice(const QString &text, const QString &color = QStringLiteral("#8a93a5"));
    void startDemoPlayback();
    void runDemoStep();

    QLineEdit    *m_hostEdit;
    QLineEdit    *m_portEdit;
    QLineEdit    *m_nickEdit;
    QPushButton  *m_connectButton;
    QPushButton  *m_disconnectButton;
    QLabel       *m_stateLabel;

    QLabel       *m_userCountLabel;
    QListWidget  *m_userList;
    QTextBrowser *m_chatView;
    QCheckBox    *m_privateCheck;
    QLineEdit    *m_inputEdit;
    QPushButton  *m_sendButton;

    QThread      *m_thread;
    NetWorker    *m_net;

    QString       m_nickName;
    bool          m_online;
    QStringList   m_demoCommands;      // 演示脚本：say 文本 / private 昵称 文本 / wait / disconnect
    int           m_demoIndex;
    QTimer       *m_demoTimer;
};

#endif // CLIENTWINDOW_H