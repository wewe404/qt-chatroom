#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""把当前 Git 仓库的提交历史导出为结构化 txt 与一张渲染图。

输出：
  docs/git-log.txt         总览 + 提交图 + 提交明细 + 统计 + 清单
  docs/git-log-graph.txt   git log --oneline --graph --decorate --all 的原始输出
  screens/git_log.png      由上面的输出渲染的图片（非界面截图，不冒充）
依赖 Pillow 与系统字体（SimSun / Microsoft YaHei）。在仓库根目录或任意目录执行均可。
"""
import os
import subprocess
import sys
from datetime import datetime
from collections import Counter

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DOCS = os.path.join(ROOT, "docs")
SCREENS = os.path.join(ROOT, "screens")


def git(*args):
    result = subprocess.run(["git", "-c", "core.quotepath=false"] + list(args),
                            cwd=ROOT, capture_output=True)
    if result.returncode != 0:
        sys.stderr.write(result.stderr.decode("utf-8", "replace"))
        raise SystemExit(result.returncode)
    return result.stdout.decode("utf-8", "replace")


def find_font(size):
    candidates = [
        r"C:\Windows\Fonts\simsun.ttc",
        r"C:\Windows\Fonts\msyh.ttc",
        r"C:\Windows\Fonts\msyhbd.ttc",
        r"C:\Windows\Fonts\consola.ttf",
    ]
    for path in candidates:
        if os.path.isfile(path):
            try:
                return ImageFont.truetype(path, size), path
            except OSError:
                continue
    return ImageFont.load_default(), "default"


def main():
    os.makedirs(DOCS, exist_ok=True)
    os.makedirs(SCREENS, exist_ok=True)

    try:
        branch = git("rev-parse", "--abbrev-ref", "HEAD").strip()
    except SystemExit:
        branch = "?"
    try:
        remote = git("remote", "get-url", "origin").strip()
    except SystemExit:
        remote = "（未配置远程仓库）"
    total = git("rev-list", "--count", "HEAD").strip()
    graph = git("log", "--graph", "--oneline", "--decorate", "--all", "--date=short").rstrip()
    overview_lines = git("log", "--oneline", "--decorate", "--all", "--date=short").rstrip()
    subjects = [line for line in git("log", "--pretty=format:%s").splitlines() if line.strip()]
    authors = Counter(line for line in git("log", "--pretty=format:%an").splitlines() if line.strip())
    file_counts = Counter()
    for line in git("log", "--pretty=format:", "--name-only").splitlines():
        line = line.strip()
        if line:
            file_counts[line] += 1
    detail = git("log", "--reverse", "--date=iso", "--pretty=format:=== %h | %ad | %an <%ae> | %s%n%n%b%n-- 文件变更 --",
                 "--name-status").rstrip()
    manifest = git("log", "--reverse", "--date=short", "--pretty=format:%h  %ad  %s").rstrip()
    latest_hash = git("rev-parse", "--short", "HEAD").strip()
    latest_subject = git("log", "-1", "--pretty=format:%s").strip()

    types = Counter()
    for subject in subjects:
        kind = subject.split(":", 1)[0].split("(", 1)[0].strip()
        types[kind if kind in ("feat", "fix", "chore", "docs", "test", "tools", "refactor") else "其他"] += 1

    now = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    out = []
    out.append("=" * 64)
    out.append("实验4（Qt 多线程聊天室）Git 提交记录")
    out.append("=" * 64)
    out.append("")
    out.append("【总览】")
    out.append("仓库路径：%s" % ROOT)
    out.append("远程仓库：%s" % remote)
    out.append("当前分支：%s" % branch)
    out.append("生成时间：%s" % now)
    out.append("提交总数：%s" % total)
    out.append("最新提交：%s  %s" % (latest_hash, latest_subject))
    out.append("")
    out.append("【一、提交图：git log --graph --oneline --decorate --all】")
    out.append(graph)
    out.append("")
    out.append("【二、提交明细（按时间正序；包含每个提交的文件变更）】")
    out.append(detail)
    out.append("")
    out.append("【三、统计】")
    out.append("1. 按提交类型统计：")
    for kind in ("chore", "feat", "fix", "test", "tools", "docs", "refactor", "其他"):
        if types.get(kind):
            out.append("   %-8s %d" % (kind, types[kind]))
    out.append("2. 按作者统计：")
    for author, count in authors.most_common():
        out.append("   %-16s %d" % (author, count))
    out.append("3. 被修改最多的文件（提交次数）：")
    for path, count in file_counts.most_common(20):
        out.append("   %2d  %s" % (count, path))
    out.append("")
    out.append("【四、提交清单（按时间正序）】")
    out.append(manifest)
    out.append("")
    out.append("【说明】")
    out.append("- 本文件由 tools/export_git_log.py 运行 git log 自动生成，未手工修改日志内容。")
    out.append("- 提交图在 screens/git_log.png 中渲染；该图由日志文本渲染得到，不是界面截图。")
    out.append("- docs/test-report.md 记录协议级测试（10/10）与 GUI 实测；原始日志在 logs/。")
    out.append("")
    text = "\n".join(out)
    with open(os.path.join(DOCS, "git-log.txt"), "w", encoding="utf-8", newline="\n") as fp:
        fp.write(text)
    with open(os.path.join(DOCS, "git-log-graph.txt"), "w", encoding="utf-8", newline="\n") as fp:
        fp.write(graph + "\n")

    # 渲染提交图
    font_path = None
    font, font_path = find_font(22)
    title_font, _ = find_font(26)
    lines = [
        "git log --oneline --graph --decorate --all",
        "",
    ] + graph.splitlines()
    line_height = 34
    padding = 36
    max_width = 1200
    for line in lines:
        try:
            w = int(title_font.getlength(line)) if line.startswith("git log") else int(font.getlength(line))
        except Exception:  # noqa: BLE001
            w = len(line) * 14
        max_width = max(max_width, w + padding * 2)
    width = min(max_width, 2200)
    height = padding * 2 + line_height * len(lines)
    image = Image.new("RGB", (width, height), (24, 24, 27))
    draw = ImageDraw.Draw(image)
    y = padding
    for idx, line in enumerate(lines):
        color = (0, 200, 150) if idx == 0 else (225, 225, 225)
        draw.text((padding, y), line, font=title_font if idx == 0 else font, fill=color)
        y += line_height
    image.save(os.path.join(SCREENS, "git_log.png"))
    print("written docs/git-log.txt, docs/git-log-graph.txt, screens/git_log.png")
    print("commits:", total, "font:", font_path, "image:", image.size)


if __name__ == "__main__":
    main()
