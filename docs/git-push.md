# GitHub 提交说明（实验4）

- 仓库地址：https://github.com/wewe404/qt-chatroom
- 默认分支：`main`
- 远程名：`origin`
- 远程配置命令（本仓库已配置）：

```bash
cd E:\FishWorkspace\qt\zuoye4\chatroom
git remote -v
# origin  https://github.com/wewe404/qt-chatroom.git (fetch)
# origin  https://github.com/wewe404/qt-chatroom.git (push)
```

推送方法（本机已保存 GitHub 凭据；如换机器需先配置 Personal Access Token）：

```bash
cd E:\FishWorkspace\qt\zuoye4\chatroom
git branch -M main
git push -u origin main
```

验证：

```bash
git ls-remote --heads origin
```

或在浏览器打开 `https://github.com/wewe404/qt-chatroom` 查看提交记录、代码、截图与文档。

## 本次提交安排

仓库按功能分阶段提交，提交信息采用 `chore / feat / test / tools / docs` 前缀：

1. `chore: 初始化 subdirs 工程、共享协议与构建入口`
2. `feat(server): 实现会话线程、线程池 JSON 解析、广播与日志`
3. `feat(client): 实现登录聊天界面、JSON 处理与私聊`
4. `test: 增加 3 客户端、私聊、快速发送与断线异常自动化测试`
5. `docs: 补充真实运行截图、测试记录、AI 辅助说明与视频录制脚本`
6. `tools: 增加 Git 提交记录导出与渲染脚本`
7. `docs: 记录 GitHub 仓库与推送说明`
8. `docs: 归档 Git 提交记录与提交图`

`docs/git-log.txt` 与 `docs/git-log-graph.txt` 由 `tools/export_git_log.py` 运行真实 `git log` 生成；`screens/git_log.png` 是该日志文本的渲染图（不是界面截图）。报告“Github日志”处使用该图。
