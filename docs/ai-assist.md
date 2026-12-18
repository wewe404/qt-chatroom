# 实验4 AI 辅助开发记录

> 工具：DeepSeek Agent（DSH，模型 deepseek-flash）。以下过程按本次实际开发、测试中发生的问题记录，不粘贴完整对话；每个问题都能在代码、测试脚本、`docs/test-results.json` 或服务器日志中追溯。

## 1. 任务与提示词

本次开发使用的任务指令（用户原话）：

> 按照 E:\FishWorkspace\qt\zuoye4 下文档要求完成 qt 作业4，不改变原有文档格式，UI 风格和实验案例一致。

同时按实验文档补充要求：服务器启动 / 停止状态明确；连接失败、服务器断开有提示；多客户端加入 / 退出后用户列表一致；广播不重复不遗漏；单个客户端异常退出不能让服务器崩溃；消息收发时界面不明显卡死；至少完成 3 类多客户端或异常测试，并说明线程任务、对象所属线程与跨线程通信方式。

## 2. AI 给出的总体方案（初版）

- 用 subdirs 工程组织 `chatserver`、`chatclient` 两个 qmake 子项目，公共协议放在 `common/protocol.h`。
- 服务器：重写 `QTcpServer::incomingConnection(qintptr)`，不创建默认 socket，而是把描述符交给每个连接一个的 `ClientSession : QThread`；在会话线程里用 `setSocketDescriptor` 创建 `QTcpSocket`，阻塞读、按行分帧、通过 `QMutex` 保护的发送队列写出。
- 线程池（选做）：`QThreadPool` + `MessageTask : QRunnable` 在池线程中解析 JSON，用 `Qt::QueuedConnection` 调回主线程处理；`QSemaphore` 限制在途消息数。
- 客户端：`QTcpSocket` 在 GUI 线程中用 `connected / readyRead / disconnected / errorOccurred` 事件驱动，不阻塞界面；界面用代码化布局 + QSS 还原参考图；私聊用底部“发送给”下拉框。
- 测试：用 Python 标准库 socket 编写协议级多客户端脚本，并写 GUI 自动登录/自动发言参数和真实窗口截图脚本。

## 3. 并发 / 运行验证

1. `tools/build.sh`：qmake + mingw32-make 编译两个 exe。
2. `tools/test_chat.py`：真实启动 `chatserver.exe`，模拟 3 个客户端、私聊、100 条连续广播、主动退出、RST 强制断开、重复昵称、非法 JSON、关闭服务器再重启、日志核对，最终 **10 / 10 通过**（`docs/test-results.json`）。
3. `tools/screenshot_gui.py`：真实启动服务器和多个 GUI 客户端，抓取 3 个客户端同时在线、广播、私聊、退出、掉线提示、连接失败等截图，共 15 张（`screens/`）。
4. 服务器日志与测试断言互相印证（见 `docs/test-report.md` 第 2 节）。

## 4. 发现的问题与修改

### 问题 1：编译期 QChar API 不匹配

- 现象：`protocol.h` 中 `QChar::isControl()` 在 Qt 6.9.2 编译报错 `has no member named 'isControl'`。
- 修改：改为 `c.category() == QChar::Other_Control`，重新编译通过。  
- 说明：这类问题不能靠“AI 说能编译”判断，必须实际构建验证。

### 问题 2：主动退出与断开的竞争（并发与断线处理）

- 现象：协议测试中“客户端主动退出”一步，最初客户端发送 `logout` 后立即关闭 socket，服务器日志有时记为“连接已断开”而不是“用户 carol 主动退出”。原因是服务器对入站 JSON 的解析在线程池中异步执行，会话线程在读到断开时结束了会话，而 `logout` 对应任务可能还没来得及在主线程处理；用户列表本身仍能更新，但“主动退出”的语义与日志会丢失。
- 验证发现：测试脚本中检查日志关键字“用户 carol 主动退出”失败（其余 9 项通过），据此定位到客户端关闭时机问题。
- 修改：
  - 客户端 `ChatClient::leave()` 发送 `logout` 后不立即断开，而是等待服务器处理并关闭连接；另加 2 秒单次定时器兜底，服务器无响应时强制 `abort()` 并回到登录页。
  - 测试脚本改为先等服务器广播新的用户列表，再关闭本地 socket，以验证“服务器已处理退出”。
  - 服务器侧保持“主线程决定用户表、会话线程只负责本连接 I/O”的约束；停止服务器时先 `requestStop`、`wait()` 会话线程，再 `deleteLater()`，避免 `QThread destroyed while running`；线程池 `waitForDone()` 后再销毁信号量。
- 结果：重跑测试 10/10 通过；`logs/test_server.log` 出现“用户 carol 主动退出（会话 #4）”“用户 carol 已退出（主动退出），在线用户：alice, bob”。

### 问题 3：避免跨线程直接操作 socket

- 设计复核时确认：`QTcpSocket` 只能在其所属线程创建、读写；主线程若直接调用会话 socket 的 `write()`，Qt 会警告甚至崩溃。
- 最终实现：主线程只调用 `ClientSession::enqueueLine()`；发送队列由 `QMutex` 保护，由会话线程在循环中排空并写入 socket；广播不直接操作 socket。
- 同时把“用户表 + 广播决策 + 日志”集中在主线程，避免多线程读写 `QHash` 的竞争。

### 问题 4：测试 / 截图工具本身的问题（不等于程序问题）

- 自动化测试初版有重复等待同一条 userlist 的断言，实际 `login()` 辅助函数已同步过三端列表，重复等待必然超时；已删除冗余断言。
- 截图脚本最初读取的服务器日志是追加打开，上一轮日志里已有 `broadcast received (type=message, sender=wliu2)`，导致 `wait_log` 提前命中、截到空聊天窗口；修正为每轮先删除旧日志，并同时等待三条发送者日志。
- 截图初期用屏幕区域抓取，窗口互相遮挡 / 阴影导致抓到别的窗口或桌面边缘；改为 Pillow 的 `ImageGrab.grab(window=hwnd)` 抓取窗口客户区，并用日志与截图逐一核对。
- 这些工具问题的修改不改变程序行为，但保证截图和报告中的数据来自本轮真实运行。

### 问题 5：协议边界与一致性（设计时修改）

- 客户端上报的 `sender` 一律被服务器用会话登录名覆盖，防止伪造发送者；未登录发消息、空消息、超长消息、含换行消息、重复昵称、不存在私聊对象、非法 JSON、超过 64 KiB 的行都有明确 error 或断开处理。
- 用户列表按字典序排序后整表广播，客户端用自己的昵称加 `*`；加入、退出都广播完整 userlist，避免增量更新造成的不一致。
- 以 `QSemaphore(256)` 限制在途消息数；会话线程在取得许可后才发 `lineReceived`，任务结束归还许可，避免快速发送时无界排队；停止时 `tryAcquire` 超时循环检查停止标志，避免退出阻塞。
- 服务器/客户端所有界面更新只在主线程槽中执行；客户端 JSON 较小，在 GUI 线程事件循环内处理，界面保持响应。

## 5. 线程归属与跨线程通信（答辩口径）

| 任务 | 执行线程 | 说明 |
| --- | --- | --- |
| 监听、用户表 / 用户名去重、日志、广播决策、停止服务器 | 主线程 | `ChatServer`、`QTcpServer`；所有 `QHash` 只在这里读写 |
| 每个连接的 socket 读取 / 写入、按行分帧、等待发送队列 | 会话线程 | `ClientSession : QThread`；socket 在 `run()` 里创建，绝不跨线程 |
| JSON 解析 / 校验 | 线程池（2~8 线程） | `MessageTask : QRunnable`；结果 `QueuedConnection` 回主线程 |
| 界面显示与交互 | GUI 线程 | `ChatClient` 的 `QTcpSocket` 用事件驱动，`ClientWindow` 只更新界面 |

- 跨线程通信：会话线程到主线程用 Qt 排队信号；主线程到会话线程用 `QMutex` 发送队列；线程池到主线程用 `QMetaObject::invokeMethod(..., Qt::QueuedConnection)`。
- 同步：`QMutex` 保护发送队列；`QSemaphore` 控制未处理消息数；`QAtomicInt` 作为会话停止标志；`QWaitCondition` 不是必需的，本实现用 20 ms 的 `waitForReadyRead` 超时轮询同时兼顾发送队列与停止请求。
- 结果：客户端 100 条连续消息发送时服务器不崩溃、界面不卡顿；强杀客户端（RST）后其余客户端列表仍一致；服务器关闭后客户端回到登录页并提示断线。

## 6. 结论

AI 生成的初版代码可以快速搭起 socket / JSON / 线程框架，但“能跑”不等于正确：线程归属、断开竞争、消息去重与发送队列上限、测试断言和截图等待条件都需要用并发测试、服务器日志和逐张截图核对。最终版本在 AI 方案上做了上述修改，并以 `tools/test_chat.py` 的 10 项断言 + `docs/test-report.md` 中的真实日志作为验收依据。
