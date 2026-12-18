#ifndef SERVERWINDOW_H
#define SERVERWINDOW_H

#include <QWidget>

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTextEdit;
class ChatServer;

class ServerWindow : public QWidget
{
    Q_OBJECT
public:
    explicit ServerWindow(QWidget *parent = nullptr);
    ~ServerWindow() override;

    void autoStart(quint16 port);      // 供自动化演示使用：启动后自动监听指定端口

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onStartClicked();
    void onStopClicked();
    void appendLog(const QString &line);
    void updateUserList(const QStringList &users);

private:
    void buildUi();
    void setRunningState(bool running, quint16 port = 0);

    ChatServer   *m_server;
    QLineEdit    *m_portEdit;
    QPushButton  *m_startButton;
    QPushButton  *m_stopButton;
    QLabel       *m_stateLabel;
    QListWidget  *m_userList;
    QLabel       *m_userCountLabel;
    QTextEdit    *m_logView;
    bool          m_running;
};

#endif // SERVERWINDOW_H