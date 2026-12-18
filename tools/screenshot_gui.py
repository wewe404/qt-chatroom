#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""用真实运行的 GUI 程序生成实验4 报告截图（不伪造界面）。

流程：
  1. 打开一个未登录的客户端 -> 登录页
  2. 启动服务器（自动监听），三个客户端自动登录并各发一条消息 -> 3 人在线、广播
  3. 关闭一个客户端 -> 其余两端用户列表更新
  4. 关闭服务器窗口（等价于点击“停止服务器”并退出）-> 客户端显示掉线提示
  5. 新开服务器，两个客户端：一个私聊，一个广播 -> 私聊截图
  6. 连接一个不存在的端口 -> 连接失败提示
截图全部保存到 screens/，服务器日志保存到 logs/。
依赖 Pillow；在 Windows 桌面上运行。
"""
import ctypes
import ctypes.wintypes
import os
import socket
import subprocess
import sys
import time
from datetime import datetime

from PIL import Image, ImageGrab

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SERVER_EXE = os.path.join(ROOT, "build", "dev", "chatserver", "debug", "chatserver.exe")
CLIENT_EXE = os.path.join(ROOT, "build", "dev", "chatclient", "debug", "chatclient.exe")
SCREEN_DIR = os.path.join(ROOT, "screens")
LOG_DIR = os.path.join(ROOT, "logs")
QT_BIN = r"E:\qt\6.9.2\mingw_64\bin"
MINGW_BIN = r"E:\qt\Tools\mingw1310_64\bin"
PORT = 1234

user32 = ctypes.windll.user32
dwmapi = ctypes.windll.dwmapi

user32.ShowWindow.argtypes = [ctypes.wintypes.HWND, ctypes.c_int]
user32.SetWindowPos.argtypes = [ctypes.wintypes.HWND, ctypes.wintypes.HWND,
                                ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_uint]
user32.GetWindowRect.argtypes = [ctypes.wintypes.HWND, ctypes.POINTER(ctypes.wintypes.RECT)]
user32.SetForegroundWindow.argtypes = [ctypes.wintypes.HWND]
dwmapi.DwmGetWindowAttribute.argtypes = [ctypes.wintypes.HWND, ctypes.wintypes.DWORD,
                                         ctypes.c_void_p, ctypes.wintypes.DWORD]

try:
    ctypes.windll.shcore.SetProcessDpiAwareness(2)
except Exception:  # noqa: BLE001
    try:
        user32.SetProcessDPIAware()
    except Exception:  # noqa: BLE001
        pass

EnumProc = ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.wintypes.HWND, ctypes.wintypes.LPARAM)

PROCS = []


def env_for_qt():
    env = os.environ.copy()
    env["PATH"] = QT_BIN + os.pathsep + MINGW_BIN + os.pathsep + env.get("PATH", "")
    return env


def start(exe, args):
    if not os.path.isfile(exe):
        raise RuntimeError("找不到程序：%s" % exe)
    proc = subprocess.Popen([exe] + list(args), env=env_for_qt(),
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                            stdin=subprocess.DEVNULL)
    PROCS.append(proc)
    return proc


def start_server(log_name, autostart=True):
    log_path = os.path.join(LOG_DIR, log_name)
    # 服务器日志以追加方式打开；每轮截图前先删掉旧日志，避免等待条件命中上一轮内容
    if os.path.exists(log_path):
        os.remove(log_path)
    args = ["--port", str(PORT), "--log-file", log_path]
    if autostart:
        args.append("--autostart")
    proc = start(SERVER_EXE, args)
    deadline = time.time() + 15
    while time.time() < deadline:
        if proc.poll() is not None:
            raise RuntimeError("服务器提前退出")
        try:
            s = socket.create_connection(("127.0.0.1", PORT), timeout=0.4)
            s.close()
            return proc, log_path
        except OSError:
            time.sleep(0.15)
    raise RuntimeError("等待服务器监听超时")


def start_client(args):
    return start(CLIENT_EXE, args)


def main_windows(pid):
    result = []

    def callback(hwnd, _lparam):
        p = ctypes.c_ulong()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(p))
        if p.value == pid and user32.IsWindowVisible(hwnd):
            length = user32.GetWindowTextLengthW(hwnd)
            if length > 0:
                buf = ctypes.create_unicode_buffer(length + 1)
                user32.GetWindowTextW(hwnd, buf, length + 1)
                result.append((hwnd, buf.value))
        return True

    user32.EnumWindows(EnumProc(callback), 0)
    return result


def wait_window(proc, timeout=12):
    deadline = time.time() + timeout
    while time.time() < deadline:
        windows = main_windows(proc.pid)
        if windows:
            return windows[0][0]
        if proc.poll() is not None:
            raise RuntimeError("进程已退出，找不到窗口 (pid=%s)" % proc.pid)
        time.sleep(0.1)
    raise TimeoutError("等待窗口超时 (pid=%s)" % proc.pid)


def visible_frame_rect(hwnd):
    """窗口可见区域（不含 DWM 阴影）。"""
    rect = ctypes.wintypes.RECT()
    if dwmapi.DwmGetWindowAttribute(hwnd, 9, ctypes.byref(rect), ctypes.sizeof(rect)) == 0 \
            and rect.right > rect.left and rect.bottom > rect.top:
        return rect
    user32.GetWindowRect(hwnd, ctypes.byref(rect))
    return rect


def all_visible_windows():
    result = []

    def callback(hwnd, _lparam):
        if user32.IsWindowVisible(hwnd):
            length = user32.GetWindowTextLengthW(hwnd)
            if length > 0:
                buf = ctypes.create_unicode_buffer(length + 1)
                user32.GetWindowTextW(hwnd, buf, length + 1)
                result.append((hwnd, buf.value))
        return True

    user32.EnumWindows(EnumProc(callback), 0)
    return result


def grab_window(proc, filename):
    """截取指定进程的窗口客户区（Pillow 的 window=HWND 通道，不含桌面阴影）。"""
    hwnd = wait_window(proc)
    user32.ShowWindow(hwnd, 9)  # SW_RESTORE
    user32.SetForegroundWindow(hwnd)
    time.sleep(0.45)
    img = ImageGrab.grab(window=hwnd)
    path = os.path.join(SCREEN_DIR, filename)
    img.save(path)
    print("screenshot ->", filename, img.size)
    return path


def wait_log(path, text, timeout=15):
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            with open(path, "r", encoding="utf-8", errors="replace") as fp:
                if text in fp.read():
                    return True
        except OSError:
            pass
        time.sleep(0.2)
    raise TimeoutError("日志中未出现：%s" % text)


def close_window(proc, timeout=8):
    hwnd = None
    try:
        windows = main_windows(proc.pid)
        hwnd = windows[0][0] if windows else None
    except Exception:  # noqa: BLE001
        pass
    if hwnd:
        user32.PostMessageW(hwnd, 0x0010, 0, 0)  # WM_CLOSE
    try:
        proc.wait(timeout=timeout)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait(timeout=5)


def close_all():
    for proc in PROCS:
        if proc.poll() is None:
            close_window(proc, timeout=3)


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


def montage(paths, out_path, target_w=620):
    images = []
    for path in paths:
        im = Image.open(path).convert("RGB")
        ratio = target_w / im.width
        images.append(im.resize((target_w, int(im.height * ratio))))
    gap = 16
    width = target_w * len(images) + gap * (len(images) + 1)
    height = max(im.height for im in images) + gap * 2
    canvas = Image.new("RGB", (width, height), "white")
    x = gap
    for im in images:
        canvas.paste(im, (x, gap))
        x += target_w + gap
    canvas.save(out_path)
    print("montage ->", os.path.basename(out_path), canvas.size)


def main():
    os.makedirs(SCREEN_DIR, exist_ok=True)
    os.makedirs(LOG_DIR, exist_ok=True)
    # 清理上一次残留的同名程序（只针对本实验的两个 exe）
    for name in ("chatserver.exe", "chatclient.exe"):
        subprocess.run(["taskkill", "/IM", name, "/F"], stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL, check=False)
    time.sleep(0.5)

    clients = []
    server = None
    try:
        # ---------- 1. 登录页 ----------
        login_client = start_client(["--host", "127.0.0.1", "--port", str(PORT), "--nick", "wliu"])
        grab_window(login_client, "s01_client_login.png")
        close_window(login_client)

        # ---------- 2. 服务器 + 3 个客户端 ----------
        server, server_log = start_server("gui_server.log")
        time.sleep(0.8)
        grab_window(server, "s02_server_started.png")

        a = start_client(["--auto-login", "--nick", "wliu", "--say", "大家好，我是 wliu"])
        clients.append(a)
        b = start_client(["--auto-login", "--nick", "wliu1", "--say", "你好，wliu"])
        clients.append(b)
        c = start_client(["--auto-login", "--nick", "wliu2", "--say", "我是 wliu2，我也来了"])
        clients.append(c)

        wait_log(server_log, "用户 wliu2 登录成功", 15)
        wait_log(server_log, "broadcast received (type=message, sender=wliu)", 20)
        wait_log(server_log, "broadcast received (type=message, sender=wliu1)", 20)
        wait_log(server_log, "broadcast received (type=message, sender=wliu2)", 20)
        time.sleep(1.2)

        pa = grab_window(a, "s03a_client_wliu.png")
        pb = grab_window(b, "s03b_client_wliu1.png")
        pc = grab_window(c, "s03c_client_wliu2.png")
        montage([pa, pb, pc], os.path.join(SCREEN_DIR, "s03_three_clients_online.png"))
        grab_window(server, "s04_server_log_after_messages.png")

        # ---------- 3. 关闭客户端 wliu2，查看其余两端用户列表 ----------
        close_window(c)
        wait_log(server_log, "用户 wliu2 已退出", 10)
        time.sleep(0.8)
        grab_window(a, "s05_after_client_exit.png")
        grab_window(server, "s06_server_log_client_exit.png")

        # ---------- 4. 停止服务器，查看客户端掉线提示 ----------
        close_window(server)
        time.sleep(0.9)
        grab_window(a, "s07_server_stopped_client.png")
        close_window(a)
        close_window(b)
        clients.clear()

        # ---------- 5. 私聊 + 广播（新服务器） ----------
        time.sleep(0.6)
        server, server_log = start_server("gui_private.log")
        time.sleep(0.8)
        a = start_client(["--auto-login", "--nick", "wliu", "--say", "这是一条私聊消息", "--to", "wliu1"])
        clients.append(a)
        b = start_client(["--auto-login", "--nick", "wliu1", "--say", "收到私聊了"])
        clients.append(b)
        wait_log(server_log, "private message received：wliu -> wliu1", 15)
        wait_log(server_log, "broadcast received (type=message, sender=wliu1)", 15)
        time.sleep(1.0)
        grab_window(a, "s08_private_sender.png")
        grab_window(b, "s09_private_receiver.png")
        grab_window(server, "s10_server_log_private.png")
        close_window(server)
        close_window(a)
        close_window(b)
        clients.clear()

        # ---------- 6. 连接失败提示 ----------
        time.sleep(0.5)
        bad_port = free_port()
        bad_client = start_client(["--auto-login", "--nick", "wliu", "--port", str(bad_port)])
        clients.append(bad_client)
        # 客户端连接超时设为 5 秒；多等一会儿，确保显示最终的错误提示而不是“正在连接”
        time.sleep(7.0)
        grab_window(bad_client, "s11_connection_refused.png")
        close_window(bad_client)
        clients.remove(bad_client)

        # ---------- 7. 服务器未启动时的界面 ----------
        server = start(SERVER_EXE, ["--port", str(PORT), "--log-file", os.path.join(LOG_DIR, "gui_idle.log")])
        time.sleep(1.0)
        grab_window(server, "s12_server_idle.png")
        close_window(server)

        print("\n全部 GUI 截图完成：", SCREEN_DIR)
        return 0
    finally:
        for proc in clients:
            try:
                if proc.poll() is None:
                    close_window(proc, timeout=3)
            except Exception:  # noqa: BLE001
                pass
        if server and server.poll() is None:
            try:
                close_window(server, timeout=5)
            except Exception:  # noqa: BLE001
                pass
        close_all()


if __name__ == "__main__":
    sys.exit(main())
