@echo off
chcp 65001 >nul
rem 实验4：启动服务器（把 Qt 和 MinGW 的 bin 加入 PATH 后启动 chatserver.exe）
set "PATH=E:\qt\6.9.2\mingw_64\bin;E:\qt\Tools\mingw1310_64\bin;%PATH%"
start "" "%~dp0..\build\dev\chatserver\debug\chatserver.exe" %*
