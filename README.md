# 实验四：多线程程序设计 —— Qt 多线程聊天室

东莞理工学院 计算机科学与技术学院 · Qt 应用程序开发

基于 QTcpServer / QTcpSocket 的多用户聊天室，采用 **subdirs** 工程组织服务器与客户端两个子项目，
服务器端使用 **QThreadPool + QRunnable 线程池**处理并发连接，并用 **QSemaphore + QMutex** 解决
连接配额与共享在线用户表的同步问题；客户端用 **QThread + moveToThread** 方式把网络 I/O 放到工作线程，
保证界面不卡顿。

## 目录结构

```
MultiThreadChat/
├─ chat.pro                 # subdirs 顶层工程
├─ common/protocol.h        # 通信协议（一行一个 JSON 帧）与调试追踪开关
├─ server/                  # 服务器子项目
│  ├─ main.cpp              # 支持 --headless / --autostart
│  ├─ serverwindow.*        # 服务器界面（端口、启停、在线用户、运行日志）
│  ├─ chatserver.*          # QTcpServer 子类：accept + 线程池分发 + 优雅停机
│  ├─ clientsession.*       # QRunnable：一条连接一个任务，独占本线程的 QTcpSocket
│  └─ clientregistry.*      # 线程安全的在线用户表（QMutex）
├─ client/                  # 客户端子项目
│  ├─ main.cpp              # 支持 --connect / --demo
│  ├─ clientwindow.*        # 客户端界面（地址、昵称、用户列表、聊天、私聊）
│  └─ networkworker.*       # 被 moveToThread 的网络对象（QTcpSocket 在工作线程）
├─ demo/                    # 自动演示脚本（say / private / wait / connect / disconnect）
├─ tools/
│  ├─ protocol_test.py      # 并发与异常场景自动化测试（17 项断言）
│  ├─ burst_repro.py        # 连发消息最小复现脚本
│  └─ capture.ps1           # 批量启动 + 自动截图
└─ screenshots/             # 实验报告用截图
```

## 编译

```bat
set PATH=D:\Qt\5.12.11\mingw73_64\bin;D:\Qt\Tools\mingw730_64\bin;%PATH%
qmake chat.pro -spec win32-g++
mingw32-make -j4
```

产物：`server\release\chatserver.exe`、`client\release\chatclient.exe`。
也可以用 Qt Creator 直接打开 `chat.pro`，选择 Desktop Qt 5.12.11 MinGW 64-bit 套件构建。

## 运行

```bat
:: 1) 启动服务器（也可以直接双击，手工填端口后点“启动服务器”）
chatserver.exe --autostart --port=8888

:: 2) 启动若干客户端（不带参数则手工填写地址/端口/昵称）
chatclient.exe --connect 127.0.0.1:8888:Alice
chatclient.exe --connect 127.0.0.1:8888:Bob
chatclient.exe --connect 127.0.0.1:8888:Carol
```

交互：勾选“私聊选中用户”并选中某位成员后发送即为私聊（由服务器中转）；不勾选则为广播。

## 通信协议

TCP 长连接，报文为「一行一个 JSON 对象」，以 `\n` 分帧，解决 TCP 粘包/拆包：

| 方向 | 报文 |
| --- | --- |
| C→S | `{"type":"login","name":"Alice"}` |
| C→S | `{"type":"public","content":"大家好"}` |
| C→S | `{"type":"private","to":"Bob","content":"悄悄话"}` |
| C→S | `{"type":"logout"}` |
| S→C | `{"type":"login_result","ok":true,"name":"Alice","reason":""}` |
| S→C | `{"type":"userlist","users":["Alice","Bob"]}` |
| S→C | `{"type":"public","from":"Alice","content":"...","time":"10:20:31"}` |
| S→C | `{"type":"private","from":"Alice","to":"Bob","content":"...","time":"..."}` |
| S→C | `{"type":"system","content":"Bob 加入了聊天室"}` |
| S→C | `{"type":"error","content":"请先登录"}` |

广播报文也会回送给发送者本人，客户端不在本地回显，从而保证“不重不漏、各端一致”。

## 线程模型

| 线程 | 承担的任务 | 关键点 |
| --- | --- | --- |
| GUI 主线程 | 界面刷新、QTcpServer::accept、转发工作线程投递的日志 | 不做任何阻塞 I/O |
| 线程池工作线程（≤16） | 一个 `ClientSession::run()` 服务一条连接：读套接字、拆帧、解析 JSON、广播/私聊 | QTcpSocket 在工作线程内创建与销毁，不跨线程操作 |
| 客户端网络线程 | `NetWorker` 的 QTcpSocket 读写与 JSON 解析 | GUI 用 `QMetaObject::invokeMethod(..., Qt::QueuedConnection)` 投递命令 |

跨线程通信：

* 工作线程 → GUI：`QMetaObject::invokeMethod(server, "emitLog", Qt::QueuedConnection, Q_ARG(QString, text))`，
  由主线程的 `ChatServer` 转发成信号。**注意**：`ClientSession` 由 `QThreadPool` 在 `run()` 返回后立即回收，
  不能在这类对象上 emit 队列信号，也不能从别的线程 `deleteLater()`，否则主线程拿到的是悬空 sender。
* 任意线程 → 某个连接：`ClientSession::enqueue()` 把字节写入由 `QMutex` 保护的发送缓冲区，
  只有该连接自己的工作线程才真正 `write()` 套接字。
* 连接配额：`QSemaphore` 初值 16，accept 时 `tryAcquire(1)`，收尾时 `release(1)`；
  关闭服务器时 `tryAcquire(16, 超时)` 一次性收齐配额，等价于等待所有会话线程安全退出（优雅停机）。

## 自动化测试

```bat
:: 无界面服务器
chatserver.exe --headless --port=9000
:: 另一个终端
python tools\protocol_test.py --port 9000
```

覆盖：3 客户端在线列表一致、广播不重不漏、私聊仅收发双方可见、重复昵称拒绝、
客户端异常掉线后列表同步、100 条连发顺序与完整性、4KB 长报文、服务器停机后重连。

调试追踪：设置环境变量 `CHAT_TRACE=1` 后，服务器会在 stderr 打印带线程号的执行轨迹。