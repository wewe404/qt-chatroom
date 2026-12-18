@echo off
chcp 65001 >nul
rem 实验4：启动客户端（可重复运行多个实例；参数原样传给 chatclient.exe）
set "PATH=E:\qt\6.9.2\mingw_64\bin;E:\qt\Tools\mingw1310_64\bin;%PATH%"
start "" "%~dp0..\build\dev\chatclient\debug\chatclient.exe" %*
