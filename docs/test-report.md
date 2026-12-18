# 实验4 测试记录（Qt 多线程聊天室）

- 测试时间：2026-12-18
- 测试环境：Windows 64 位，Qt 6.9.2（MinGW 13.1，qmake + mingw32-make），Python 3.12.14，Pillow 12.3.0，Git 2.53.0
- 服务器程序：`build/dev/chatserver/debug/chatserver.exe`；客户端：`build/dev/chatclient/debug/chatclient.exe`
- 自动化脚本：`tools/test_chat.py`、`tools/screenshot_gui.py`
- 原始结果：`docs/test-results.json`、`logs/test_server.log`、`logs/gui_server.log`、`logs/gui_private.log`

## 1. 构建

```bash
cd E:\FishWorkspace\qt\zuoye4\chatroom
bash tools/build.sh
```

结果：qmake -r 生成 `chatserver` / `chatclient` 两个子项目 Makefile，编译链接成功，无错误；产物为 `build/dev/chatserver/debug/chatserver.exe` 与 `build/dev/chatclient/debug/chatclient.exe`。

第一次编译发现 `QChar::isControl()` 在 Qt 6.9 中不存在，已改为 `c.category() == QChar::Other_Control` 后通过（见 `docs/ai-assist.md`）。

## 2. 协议级自动化测试（10 / 10 通过）

`tools/test_chat.py` 真实启动 `chatserver.exe --autostart --port <空闲端口> --log-file logs/test_server.log`，用 Python 标准库 socket 建立多个 TCP 客户端，按 NDJSON 协议收发。断言覆盖“是否收到、是否重复、其他人是否不应收到”，并核对服务器日志。

| 序号 | 场景 | 操作与预期 | 实际结果 |
| --- | --- | --- | --- |
| 1 | 3 个客户端同时在线 | alice、bob、carol 依次登录，每端最终 userlist 都是 `["alice","bob","carol"]` | 通过（每次登录都会向所有在线端广播 userlist） |
| 2 | 广播不重复不遗漏 | alice 发送一条广播，伪造 sender 为“冒充者”；三端应各收到 1 条、sender 必须是 alice | 通过；三端重复计数均为 0，服务器将 sender 覆盖为 alice |
| 3 | 私聊 | alice → bob 私聊，bob 与发送者 alice 收到，carol 不应收到；目标不在线返回 error | 通过；carol 未收到私聊；目标不在线返回“私聊对象‘nobody’不在线” |
| 4 | 连续快速发送 100 条 | alice 连续发送 rapid-000 ~ rapid-099，三端各收到 100 条且无重复 | 通过；alice=bob=carol=100/100 |
| 5 | 客户端主动退出 | carol 发送 logout，服务器处理后，alice / bob 的用户列表变为 2 人 | 通过；日志记录“用户 carol 主动退出” |
| 6 | 客户端异常断开 | frank 登录后以 SO_LINGER(1,0) 触发 RST 强断；服务器不崩溃，两端列表回到 2 人，继续聊天 | 通过；frank 被移除，alice/bob 继续通信 |
| 7 | 重复昵称与非法 JSON | alice 用已存在的昵称登录，应被拒绝；换 dave 登录成功；发送非 JSON 文本应收到 error 且后续消息仍正常 | 通过；错误提示分别为“昵称‘alice’已被占用，请更换昵称”“JSON 解析失败：illegal value” |
| 8 | 服务器关闭与重启 | 向服务器窗口发送 WM_CLOSE（等价于关闭窗口：停止服务器后退出），客户端感知断开；同端口重启服务器后可重新登录通信 | 通过；日志含“服务器已停止”，重启后 grace 登录并发送消息成功 |
| 9 | 服务器日志核对 | 日志应记录启动、连接、JSON、广播、私聊、主动退出、解析失败、停止 | 通过；日志 48609 字节，13 个关键字全部命中 |
| 10 | 服务器启动 | 启动后成功监听随机空闲端口（并行测试不冲突） | 通过 |

原始结果文件 `docs/test-results.json` 中 `passed = 10`、`total = 10`。

### 日志证据（节选）

- 登录与用户列表（`logs/gui_server.log`）：
  - `用户 wliu 登录成功（会话 #2）`
  - `broadcast received (type=newuser, username=wliu1)`
  - `broadcast received (type=userlist)` → `Sending to wliu - {"type":"userlist","userlist":["wliu","wliu1"]}`
- 快速发送（`logs/test_server.log`）：`rapid-000` 到 `rapid-099` 的 `JSON received` 及 `Sending to alice/bob/carol` 均存在；由脚本逐条计数确认 100/100。
- 私聊（`logs/test_server.log`）：`private message received：alice -> bob`，随后分别 `Sending to bob` 与 `Sending to alice`（发送方回显），carol 连接上看不到该消息。
- 异常断开（`logs/test_server.log`）：`用户 frank 已退出（连接已断开（The remote host closed the connection）），在线用户：alice, bob`，服务器进程仍在运行。
- 主动退出（`logs/test_server.log`）：`用户 carol 主动退出（会话 #4）`、`用户 carol 已退出（主动退出），在线用户：alice, bob`。
- 非法 JSON（`logs/test_server.log`）：`[会话 #2] JSON 解析失败：illegal value`，客户端收到 error，随后广播仍然成功。

## 3. GUI 实测与截图（真实运行）

`tools/screenshot_gui.py` 启动真实的 `chatserver.exe` 和 `chatclient.exe`，用命令行参数自动登录 / 发送辅助测试，使用 Pillow 的窗口句柄截图得到窗口客户区（1203×959 物理像素）。所有图片保存在 `screens/`：

| 场景 | 截图 | 说明 |
| --- | --- | --- |
| 登录页 | `s01_client_login.png` | 绿色标题横幅 + 居中圆角登录卡片，昵称预填 wliu |
| 服务器启动 | `s02_server_started.png` | 日志显示监听 1234 端口、按钮为“停止服务器” |
| 3 客户端同时在线 | `s03_three_clients_online.png`（三个真实窗口拼合）、`s03a/b/c` | 每端用户列表均为 wliu*、wliu1、wliu2，消息区显示三条广播 |
| 服务器日志（消息与 JSON） | `s04_server_log_after_messages.png` | 可见 JSON received、broadcast received、Sending to，以及每条广播发给三个用户 |
| 客户端退出后的列表 | `s05_after_client_exit.png`、`s06_server_log_client_exit.png` | 关闭 wliu2 后，wliu 窗口列表只剩 wliu*、wliu1；服务器日志记录 wliu2 退出并广播新 userlist |
| 服务器关闭提示 | `s07_server_stopped_client.png` | 关闭服务器窗口后客户端回到登录页并显示红字“与服务器的连接已断开” |
| 私聊（选做） | `s08_private_sender.png`、`s09_private_receiver.png`、`s10_server_log_private.png` | wliu → wliu1 的私聊；发送方显示“我 -> wliu1（私聊）”，接收方显示“wliu -> 我（私聊）”；服务器日志有 private message received 及两次 Sending to |
| 连接失败提示 | `s11_connection_refused.png` | 连接未监听端口，显示红字“连接服务器失败：Connection refused”，登录按钮恢复可用 |
| 服务器未启动界面 | `s12_server_idle.png` | 空日志区 + “启动服务器”按钮，启动状态明确 |

说明：

- 3 客户端拼合图由三个分别在真实运行窗口上截下的客户区图片拼成，未修改界面内容；单独截图在 `s03a/b/c`。
- 截图脚本会先删除同名的上一轮日志再启动服务器，避免“等待日志出现”的断言命中旧日志（这个问题曾在调试中遇到，修正后重新生成全部截图）。
- 截图前的客户端自动发送为辅助调试功能（`--say` / `--to`），服务器和客户端均为真实进程，通过真实 TCP 通信。

## 4. 复现命令

```bash
cd E:\FishWorkspace\qt\zuoye4\chatroom
bash tools/build.sh
python tools/test_chat.py
python tools/screenshot_gui.py
```

测试脚本以退出码 0 表示全部通过；若失败会打印失败项、期望与当前消息队列，并写入 `docs/test-results.json`。截图脚本在 Windows 桌面上运行，会临时创建 / 关闭本实验的进程；结束后应无残留的 `chatserver.exe` / `chatclient.exe`。

## 5. 测试视频

按实验要求，视频由本人录制并以附件提交，录制步骤见 `docs/测试视频录制脚本.md`。视频内容覆盖：3 个客户端同时在线、广播、私聊（选做）、加入 / 退出后的用户列表、至少 1 个断线或异常场景，以及 Git 提交历史。
