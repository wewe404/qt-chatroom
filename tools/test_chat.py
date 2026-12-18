#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""实验4 协议级自动化测试（不依赖 GUI 操作）。

启动真实的 chatserver.exe，用多个 TCP 客户端（按 NDJSON 协议）测试：
  1. 3 个客户端并发/依次登录，用户列表一致
  2. 广播消息：所有在线客户端各收到一次，不重复不遗漏
  3. 私聊：只有发送方和接收方收到，第三方收不到；目标不在线有错误提示
  4. 连续快速发送 100 条消息：不重复不遗漏
  5. 客户端主动退出后用户列表一致
  6. 客户端异常断开（SO_LINGER 触发 RST）后服务器不崩溃、用户列表一致
  7. 重复昵称登录被拒绝，换个昵称可继续登录；非法 JSON 有错误提示
  8. 关闭服务器（WM_CLOSE，等价于“停止服务器”并退出）后客户端感知断开；
     重启服务器后可以重新登录、发送消息
另外检查服务器日志中是否有关键事件。

用法（在任意目录执行均可）：
    python tools/test_chat.py
结果写入 docs/test-results.json，日志在 logs/test_server.log。
"""
import ctypes
import ctypes.wintypes
import json
import os
import shutil
import socket
import struct
import subprocess
import sys
import time
from datetime import datetime

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SERVER_EXE = os.path.join(ROOT, "build", "dev", "chatserver", "debug", "chatserver.exe")
LOG_DIR = os.path.join(ROOT, "logs")
LOG_FILE = os.path.join(LOG_DIR, "test_server.log")
RESULTS_FILE = os.path.join(ROOT, "docs", "test-results.json")
QT_BIN = r"E:\qt\6.9.2\mingw_64\bin"
MINGW_BIN = r"E:\qt\Tools\mingw1310_64\bin"

RESULTS = []
SERVER = None


def record(name, ok, detail=""):
    RESULTS.append({"name": name, "ok": bool(ok), "detail": detail})
    print(("PASS  " if ok else "FAIL  ") + name + (("  | " + detail) if detail else ""))


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


def make_env():
    env = os.environ.copy()
    env["PATH"] = QT_BIN + os.pathsep + MINGW_BIN + os.pathsep + env.get("PATH", "")
    return env


def start_server(port, log_file):
    if not os.path.isfile(SERVER_EXE):
        raise RuntimeError("找不到服务器程序：%s（先运行 tools/build.sh）" % SERVER_EXE)
    proc = subprocess.Popen(
        [SERVER_EXE, "--autostart", "--port", str(port), "--log-file", log_file],
        env=make_env(),
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    deadline = time.time() + 15
    while time.time() < deadline:
        if proc.poll() is not None:
            raise RuntimeError("服务器进程提前退出，退出码 %s" % proc.returncode)
        try:
            probe = socket.create_connection(("127.0.0.1", port), timeout=0.5)
            probe.close()
            return proc
        except OSError:
            time.sleep(0.15)
    raise RuntimeError("等待服务器监听端口 %d 超时" % port)


def close_window(proc, timeout=12):
    """向服务器进程的主窗口发送 WM_CLOSE（等价于关闭服务器窗口：stopServer 后退出）。"""
    user32 = ctypes.windll.user32
    hwnds = []
    EnumProc = ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.wintypes.HWND, ctypes.wintypes.LPARAM)

    def callback(hwnd, _lparam):
        pid = ctypes.c_ulong()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
        if pid.value == proc.pid and user32.IsWindowVisible(hwnd):
            hwnds.append(hwnd)
        return True

    user32.EnumWindows(EnumProc(callback), 0)
    for hwnd in hwnds:
        user32.PostMessageW(hwnd, 0x0010, 0, 0)  # WM_CLOSE
    try:
        proc.wait(timeout=timeout)
        return True
    except subprocess.TimeoutExpired:
        return False


class TestClient:
    def __init__(self, port, name=""):
        self.name = name
        self.closed = False
        self.sock = socket.create_connection(("127.0.0.1", port), timeout=5)
        self.sock.settimeout(0.1)
        self.buf = b""
        self.inbox = []

    def _pump(self, duration):
        end = time.time() + duration
        while time.time() < end:
            try:
                data = self.sock.recv(65536)
                if not data:
                    self.closed = True
                    break
                self.buf += data
                while b"\n" in self.buf:
                    line, self.buf = self.buf.split(b"\n", 1)
                    line = line.strip()
                    if line:
                        self.inbox.append(json.loads(line.decode("utf-8")))
            except socket.timeout:
                pass
            except OSError:
                self.closed = True
                break

    def send(self, obj):
        self.sock.sendall(json.dumps(obj, ensure_ascii=False).encode("utf-8") + b"\n")

    def send_raw(self, data):
        self.sock.sendall(data)

    def wait_for(self, pred, timeout=5.0):
        """等待满足条件的消息；匹配之前的消息直接丢弃，保持后续断言简单。"""
        deadline = time.time() + timeout
        while time.time() < deadline:
            self._pump(0.05)
            for i, msg in enumerate(self.inbox):
                if pred(msg):
                    del self.inbox[: i + 1]
                    return msg
            if self.closed:
                raise ConnectionError("连接已关闭，未等到期望的消息（%s）" % self.name)
        raise TimeoutError("等待消息超时（%s）；当前队列 %s" % (self.name, self.inbox[:5]))

    def collect(self, duration=0.5):
        self._pump(duration)
        msgs = self.inbox[:]
        self.inbox.clear()
        return msgs

    def wait_userlist(self, names, timeout=5.0):
        expected = sorted(names)
        return self.wait_for(
            lambda m: m.get("type") == "userlist" and sorted(m.get("userlist", [])) == expected,
            timeout,
        )

    def login(self, name, existing=(), timeout=5.0):
        self.name = name
        self.send({"type": "login", "username": name})
        expected = [c.name for c in existing] + [name]
        self.wait_userlist(expected, timeout)
        for other in existing:
            other.wait_userlist(expected, timeout)
        return self

    def wait_closed(self, timeout=8.0):
        deadline = time.time() + timeout
        while time.time() < deadline:
            self._pump(0.1)
            if self.closed:
                return True
        return self.closed

    def close(self):
        try:
            self.sock.close()
        except OSError:
            pass
        self.closed = True


def wait_messages(client, sender, texts, timeout=20.0):
    """收集指定 sender 的 text 集合，返回 (命中列表, 多余重复列表)。"""
    wanted = set(texts)
    found = []
    deadline = time.time() + timeout
    while time.time() < deadline:
        client._pump(0.1)
        keep = []
        for msg in client.inbox:
            if msg.get("type") == "message" and msg.get("sender") == sender and msg.get("text") in wanted:
                found.append(msg["text"])
            else:
                keep.append(msg)
        client.inbox = keep
        if len(found) >= len(wanted):
            break
    time.sleep(0.6)
    client._pump(0.1)
    extra = []
    keep = []
    for msg in client.inbox:
        if msg.get("type") == "message" and msg.get("sender") == sender and msg.get("text") in wanted:
            extra.append(msg["text"])
        else:
            keep.append(msg)
    client.inbox = keep
    return found, extra


def main():
    global SERVER
    os.makedirs(LOG_DIR, exist_ok=True)
    os.makedirs(os.path.dirname(RESULTS_FILE), exist_ok=True)
    if os.path.exists(LOG_FILE):
        os.remove(LOG_FILE)

    port = free_port()
    print("测试端口：%d，服务器程序：%s" % (port, SERVER_EXE))
    clients = []

    try:
        SERVER = start_server(port, LOG_FILE)
        record("服务器启动", True, "端口 %d，日志 %s" % (port, LOG_FILE))

        # ---------------- 1. 三个客户端登录 ----------------
        try:
            alice = TestClient(port).login("alice")
            clients.append(alice)
            bob = TestClient(port).login("bob", [alice])
            clients.append(bob)
            carol = TestClient(port).login("carol", [alice, bob])
            clients.append(carol)
            # login() 中新的客户端会收到 userlist，已有客户端也会收到 newuser + userlist；
            # 因此此时三端的最终用户列表都已被同步核对为 [alice, bob, carol]。
            record("3 个客户端同时在线且用户列表一致", True, "alice / bob / carol")
        except Exception as exc:  # noqa: BLE001
            record("3 个客户端同时在线且用户列表一致", False, repr(exc))
            raise

        # ---------------- 2. 广播 ----------------
        try:
            alice.send({"type": "message", "sender": "冒充者", "text": "大家好，我是 alice"})
            for c in clients:
                c.wait_for(lambda m, c=c: m.get("type") == "message" and m.get("text") == "大家好，我是 alice"
                           and m.get("sender") == "alice")
            extra_counts = {}
            for c in clients:
                extra = [m for m in c.collect(0.5)
                         if m.get("type") == "message" and m.get("text") == "大家好，我是 alice"]
                extra_counts[c.name] = len(extra)
            assert all(v == 0 for v in extra_counts.values()), "出现重复广播：%s" % extra_counts
            record("广播消息三人各收到一次，不重复不遗漏", True,
                   "客户端伪造的 sender 被服务器覆盖为 alice；重复计数=%s" % extra_counts)
        except Exception as exc:  # noqa: BLE001
            record("广播消息三人各收到一次，不重复不遗漏", False, repr(exc))
            raise

        # ---------------- 3. 私聊 ----------------
        try:
            alice.send({"type": "private", "receiver": "bob", "text": "只有 bob 能看到的密语"})
            bob_msg = bob.wait_for(lambda m: m.get("type") == "private" and m.get("text") == "只有 bob 能看到的密语")
            alice_msg = alice.wait_for(lambda m: m.get("type") == "private" and m.get("text") == "只有 bob 能看到的密语")
            assert bob_msg.get("sender") == "alice" and bob_msg.get("receiver") == "bob"
            assert alice_msg.get("sender") == "alice" and alice_msg.get("receiver") == "bob"
            leaked = [m for m in carol.collect(0.5) if m.get("type") == "private"]
            assert not leaked, "第三方收到了私聊消息：%s" % leaked
            # 私聊目标不在线
            alice.send({"type": "private", "receiver": "nobody", "text": "这条发不出去"})
            err = alice.wait_for(lambda m: m.get("type") == "error")
            assert "不在线" in err.get("message", ""), err
            record("私聊经服务器中转，仅发送方与接收方可见", True,
                   "carol 未收到；目标不在线返回 error：%s" % err.get("message"))
        except Exception as exc:  # noqa: BLE001
            record("私聊经服务器中转，仅发送方与接收方可见", False, repr(exc))
            raise

        # ---------------- 4. 快速发送 100 条 ----------------
        try:
            for c in clients:
                c.collect(0.2)  # 清空残留
            texts = ["rapid-%03d" % i for i in range(100)]
            for text in texts:
                alice.send({"type": "message", "text": text})
            summary = []
            for c in clients:
                found, extra = wait_messages(c, "alice", texts, timeout=20.0)
                assert len(found) == 100, "%s 收到 %d 条，重复/遗漏：%s" % (c.name, len(found), sorted(set(texts) - set(found)))
                assert sorted(found) == sorted(texts)
                assert not extra, "%s 出现重复消息：%s" % (c.name, extra)
                summary.append("%s=100/100" % c.name)
            record("连续快速发送 100 条，广播不重复不遗漏", True, "，".join(summary))
        except Exception as exc:  # noqa: BLE001
            record("连续快速发送 100 条，广播不重复不遗漏", False, repr(exc))
            raise

        # ---------------- 5. 客户端主动退出 ----------------
        try:
            # 先发 logout，等服务器处理并广播新的用户列表，再关闭本地 socket
            carol.send({"type": "logout"})
            alice.wait_userlist(["alice", "bob"])
            bob.wait_userlist(["alice", "bob"])
            carol.wait_closed()
            carol.close()
            clients.remove(carol)
            record("客户端主动退出后其余用户列表同步", True, "carol 退出，alice/bob 的列表变为 2 人")
        except Exception as exc:  # noqa: BLE001
            record("客户端主动退出后其余用户列表同步", False, repr(exc))
            raise

        # ---------------- 6. 异常断开（RST） ----------------
        try:
            frank = TestClient(port).login("frank", [alice, bob])
            clients.append(frank)
            # SO_LINGER 开启且超时为 0 -> close 时发送 RST，模拟客户端崩溃/拔网线
            frank.sock.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
            frank.sock.close()
            frank.closed = True
            alice.wait_userlist(["alice", "bob"])
            bob.wait_userlist(["alice", "bob"])
            clients.remove(frank)
            # 服务器不应崩溃，仍可广播
            alice.send({"type": "message", "text": "异常断开后仍然可用"})
            bob.wait_for(lambda m: m.get("type") == "message" and m.get("text") == "异常断开后仍然可用")
            alice.wait_for(lambda m: m.get("type") == "message" and m.get("text") == "异常断开后仍然可用")
            assert SERVER.poll() is None, "服务器进程已退出"
            record("客户端异常断开（RST）后服务器稳定且用户列表一致", True,
                   "frank 被移除，alice/bob 继续通信")
        except Exception as exc:  # noqa: BLE001
            record("客户端异常断开（RST）后服务器稳定且用户列表一致", False, repr(exc))
            raise

        # ---------------- 7. 重复昵称、非法 JSON ----------------
        try:
            dup = TestClient(port)
            dup.send({"type": "login", "username": "alice"})
            err = dup.wait_for(lambda m: m.get("type") == "error")
            assert "已被占用" in err.get("message", ""), err
            # 同一连接换一个昵称可以继续登录（服务器不强制断开）
            dup.login("dave", [alice, bob])
            clients.append(dup)
            dup.send({"type": "logout"})
            dup.close()
            clients.remove(dup)
            alice.wait_userlist(["alice", "bob"])
            bob.wait_userlist(["alice", "bob"])

            alice.send_raw(b"this is not json\n")
            err2 = alice.wait_for(lambda m: m.get("type") == "error")
            assert "JSON" in err2.get("message", ""), err2
            alice.send({"type": "message", "text": "非法 JSON 之后仍可聊天"})
            bob.wait_for(lambda m: m.get("type") == "message" and m.get("text") == "非法 JSON 之后仍可聊天")
            alice.wait_for(lambda m: m.get("type") == "message" and m.get("text") == "非法 JSON 之后仍可聊天")
            record("重复昵称被拒绝、非法 JSON 有提示且不影响后续通信", True,
                   "重复昵称：%s；非法 JSON：%s" % (err.get("message"), err2.get("message")))
        except Exception as exc:  # noqa: BLE001
            record("重复昵称被拒绝、非法 JSON 有提示且不影响后续通信", False, repr(exc))
            raise

        # ---------------- 8. 服务器关闭与重连 ----------------
        try:
            alive_before = SERVER.poll() is None
            stopped = close_window(SERVER)
            assert alive_before
            for c in clients:
                assert c.wait_closed(8.0), "%s 没检测到服务器断开" % c.name
            assert stopped, "服务器未在 WM_CLOSE 后退出"
            log_text = open(LOG_FILE, "r", encoding="utf-8", errors="replace").read()
            assert "服务器已停止" in log_text, "日志中缺少“服务器已停止”"
            for c in clients:
                c.close()
            clients.clear()

            SERVER = start_server(port, LOG_FILE)
            grace = TestClient(port).login("grace")
            clients.append(grace)
            grace.send({"type": "message", "text": "服务器重启后我又来了"})
            grace.wait_for(lambda m: m.get("type") == "message" and m.get("text") == "服务器重启后我又来了")
            record("服务器关闭后客户端感知断开，重启后可重新登录通信", True,
                   "旧连接收到断开；服务器日志含“服务器已停止”；重启后 grace 登录成功")
        except Exception as exc:  # noqa: BLE001
            record("服务器关闭后客户端感知断开，重启后可重新登录通信", False, repr(exc))
            raise

        # ---------------- 9. 服务器日志核对 ----------------
        try:
            stopped = close_window(SERVER)
            assert stopped, "第二次停止服务器失败"
            for c in clients:
                c.close()
            clients.clear()
            log_text = open(LOG_FILE, "r", encoding="utf-8", errors="replace").read()
            checks = [
                "服务器已启动，正在监听端口",
                "新的用户连接上了",
                "用户 alice 登录成功",
                "JSON received",
                "broadcast received (type=message, sender=alice)",
                "broadcast received (type=userlist)",
                "Sending to alice - ",
                "private message received：alice -> bob",
                "用户 carol 主动退出",
                "frank",
                "登录失败：昵称 alice 已被占用",
                "JSON 解析失败",
                "服务器已停止",
            ]
            missing = [key for key in checks if key not in log_text]
            assert not missing, "日志缺少：%s" % missing
            record("服务器日志记录了连接、JSON、广播、私聊、退出与停止", True,
                   "日志 %d 字节，检查 %d 个关键字" % (len(log_text.encode("utf-8")), len(checks)))
        except Exception as exc:  # noqa: BLE001
            record("服务器日志记录了连接、JSON、广播、私聊、退出与停止", False, repr(exc))

    finally:
        for c in clients:
            c.close()
        if SERVER and SERVER.poll() is None:
            if not close_window(SERVER, timeout=8):
                SERVER.kill()
        try:
            SERVER.wait(timeout=5)
        except Exception:  # noqa: BLE001
            pass

    # 写结果
    passed = sum(1 for r in RESULTS if r["ok"])
    payload = {
        "time": datetime.now().strftime("%Y-%m-%d %H:%M:%S"),
        "port": port,
        "server_exe": SERVER_EXE,
        "log_file": LOG_FILE,
        "passed": passed,
        "total": len(RESULTS),
        "results": RESULTS,
    }
    os.makedirs(os.path.dirname(RESULTS_FILE), exist_ok=True)
    with open(RESULTS_FILE, "w", encoding="utf-8") as fp:
        json.dump(payload, fp, ensure_ascii=False, indent=2)
    print("\n===== 结果：%d / %d 通过 =====" % (passed, len(RESULTS)))
    print("结果文件：%s" % RESULTS_FILE)
    return 0 if passed == len(RESULTS) else 1


if __name__ == "__main__":
    sys.exit(main())
