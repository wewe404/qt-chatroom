# 实验4 多线程程序设计 —— Qt 多用户聊天室

东莞理工学院《Qt 应用程序开发》实验4：基于 QTcpServer / QTcpSocket 的多线程多用户聊天室。
界面对照实验文档中的参考图实现：绿色标题横幅、居中圆角登录框、左侧消息区 + 右侧用户列表、服务器日志窗口。

## 功能

- 客户机 / 服务器模型（TCP，NDJSON 协议，一行一条 JSON）
- 多客户端同时在线，用户列表实时同步；自己的昵称后显示 `*`
- 广播消息：所有在线客户端各收到一次，发送者自己也会收到
- 私聊（选做）：经服务器中转，仅发送方和接收方可见；底部“发送给”下拉框选择对象
- 线程池（选做）：`QThreadPool` + `MessageTask(QRunnable)` 解析 JSON；`QSemaphore` 控制在途消息数
- 每个客户端连接一个会话线程（`ClientSession : QThread`），socket 只在其所属线程内访问
- 服务器启动 / 停止按钮、日志窗口与日志文件；客户端连接失败、服务器断开、重复昵称、非法 JSON 等提示
- 调试辅助：`--auto-login`、`--say`、`--to`、`--autostart`、`--log-file` 等命令行参数

## 快速开始

环境：Qt 6.9.2（MinGW 13.1），`qmake` + `mingw32-make`。本机 Qt 位于 `E:\qt\6.9.2\mingw_64`。

```bash
cd E:\FishWorkspace\qt\zuoye4\chatroom
bash tools/build.sh
```

产物：

- `build/dev/chatserver/debug/chatserver.exe`
- `build/dev/chatclient/debug/chatclient.exe`

直接双击运行（脚本会自动把 Qt / MinGW 的 bin 加入 PATH）：

- `tools\run_server.bat`：启动服务器，界面中点击“启动服务器”
- `tools\run_client.bat`：启动一个客户端；可重复运行多个实例
- `tools\run_server.bat --autostart`：启动后自动监听 1234 端口
- `tools\run_client.bat --auto-login --nick wliu`：自动登录（便于快速演示 / 截图）

也可以设置好 PATH 后直接运行 exe：

```bat
set PATH=E:\qt\6.9.2\mingw_64\bin;E:\qt\Tools\mingw1310_64\bin;%PATH%
build\dev\chatserver\debug\chatserver.exe --port 1234 --log-file logs\server.log
build\dev\chatclient\debug\chatclient.exe --host 127.0.0.1 --port 1234 --nick wliu
```

## 命令行参数

服务器 `chatserver.exe`：

| 参数 | 说明 |
| --- | --- |
| `--port <port>` | 监听端口，默认 1234 |
| `--log-file <path>` | 日志文件，默认当前目录 `server.log` |
| `--autostart` | 启动后自动开始监听（辅助调试 / 截图） |

客户端 `chatclient.exe`：

| 参数 | 说明 |
| --- | --- |
| `--host <host>` | 服务器地址，默认 `127.0.0.1` |
| `--port <port>` | 服务器端口，默认 1234 |
| `--nick <nick>` | 预填 / 自动登录使用的昵称 |
| `--auto-login` | 启动约 0.6 秒后自动登录（辅助调试 / 截图） |
| `--say <text>` | 登录 4 秒后自动发送一条消息（辅助调试 / 截图） |
| `--to <nick>` | 配合 `--say` 使用：发给指定用户（私聊）；缺省为广播 |

## 目录结构

```
chatroom/
├─ chatroom.pro                 subdirs 工程入口
├─ common/protocol.h            协议常量、JSON 行编码、昵称校验
├─ chatserver/
│  ├─ chatserver.{h,cpp}        ChatTcpServer（重写 incomingConnection）、ChatServer（用户表/广播/日志/线程池）
│  ├─ clientsession.{h,cpp}     每连接一个 QThread；线程内创建 socket、阻塞读写、发送队列
│  ├─ messagetask.{h,cpp}       QThreadPool 任务：解析 JSON，QueuedConnection 回到主线程
│  ├─ serverwindow.{h,cpp}      服务器日志窗口
│  └─ main.cpp
├─ chatclient/
│  ├─ chatclient.{h,cpp}        QTcpSocket、事件驱动读取、登录/聊天/私聊 JSON 处理
│  ├─ clientwindow.{h,cpp}      登录页/聊天页、QSS、用户列表、发送给下拉框
│  └─ main.cpp
├─ tools/                       构建、协议测试、GUI 截图、Git 日志导出脚本、启动 bat
├─ docs/                        测试记录、AI 辅助过程、视频录制脚本、Git 说明/日志
├─ screens/                     真实运行截图（1203×959，Pillow 抓取窗口客户区）
├─ logs/                        服务器日志（测试与 GUI 演示）
└─ build/                       构建输出（不提交）
```

## 线程模型

| 对象 | 所属线程 | 职责 |
| --- | --- | --- |
| `ChatServer`、`QTcpServer`、`ServerWindow` | 主线程 | 监听、用户表、广播决策、日志、界面更新；所有写操作都在主线程 |
| `ClientSession`（每连接一个） | 会话线程（`run()`） | 线程内 `setSocketDescriptor` 创建、读取、写入 `QTcpSocket`；阻塞 `waitForReadyRead(20)` 按行读取 |
| `MessageTask` | `QThreadPool` 工作线程 | 解析 / 校验单条 JSON，结果用 `QMetaObject::invokeMethod(..., Qt::QueuedConnection)` 回到主线程 |
| `ChatClient`、`ClientWindow` | GUI 线程 | 非阻塞 `QTcpSocket`：connected / readyRead / disconnected 信号驱动，不阻塞界面 |

跨线程通信：

- 会话线程 → 主线程：`lineReceived / sessionError / sessionEnded` 信号（排队到主线程事件循环）
- 解析任务 → 主线程：`QueuedConnection` 的 lambda 调用 `ChatServer::handleParsed`
- 主线程 → 会话线程：`ClientSession::enqueueLine()` 把数据放入 `QMutex` 保护的发送队列；会话线程在下一个 20 ms 轮询周期内排空并写 socket
- 同步：`QMutex` 保护发送队列；`QSemaphore` 限制在途消息数（上限 256）实现背压；会话线程退出标志用原子变量
- 退出：停止服务器时先置停止标志、唤醒 / 等待会话线程结束，再 `deleteLater()`；线程池 `waitForDone()` 后再销毁服务器

## 协议（每行一条 JSON）

客户端 → 服务器：

```json
{"type":"login","username":"wliu"}
{"type":"message","text":"你好"}
{"type":"private","receiver":"wliu1","text":"密语"}
{"type":"logout"}
```

服务器 → 客户端：

```json
{"type":"newuser","username":"wliu1"}
{"type":"userlist","userlist":["wliu","wliu1"]}
{"type":"message","sender":"wliu","text":"你好"}
{"type":"private","sender":"wliu","receiver":"wliu1","text":"密语"}
{"type":"error","message":"..."}
```

说明：服务器以会话绑定的用户名覆盖客户端提交的 `sender`（防伪造）；未登录发消息、重复昵称、非法 JSON、超过 64 KiB 的行、超过 2000 字符或含换行的消息等都会返回明确的 `error`。单条消息按行分帧，避免粘包导致的重复 / 遗漏。

## 测试与截图

```bash
# 协议级自动化测试（真实启动 chatserver.exe；3 客户端、广播、私聊、100 条快发、主动退出、RST 异常断开、重复昵称、非法 JSON、关闭重启、日志核对）
python tools/test_chat.py

# 真实 GUI 截图（服务器 + 3 个客户端自动登录；需要 Windows 桌面与 Pillow）
python tools/screenshot_gui.py
```

结果见 `docs/test-report.md`、`docs/test-results.json`、`logs/`；截图为真实运行窗口的客户区截图，没有修图。测试视频按实验要求由本人录制，步骤见 `docs/测试视频录制脚本.md`。

## 已知限制

- 客户端消息解析也在 GUI 线程（JSON 很小，不会明显卡顿）；如需更大并发可以把客户端解析也移入线程池。
- 广播顺序按服务器接收顺序处理；不同客户端并发提交的消息不保证全局一致顺序，但每条消息只投递一次。
- 关闭服务器会立即断开所有客户端；客户端不会自动重连，回到登录页后可手动重新登录。
- 连接超时为 5 秒；日志窗口最多保留 4000 行。
