#!/usr/bin/env bash
# 一键构建（实验4）：Qt 6.9.2 + MinGW 13.1（Qt 自带的 MinGW 工具链）
# 注意：qmake 必须在干净的 Windows 进程中运行，PATH 里 Qt 的 bin 和 MinGW 在前，
#       避免误用系统 msys64 的 g++（否则链接会报 __imp___argc 之类的错误）。
set -euo pipefail

PROJ='E:\FishWorkspace\qt\zuoye4\chatroom'
BUILD="$PROJ\build\dev"
QT_BIN='E:\qt\6.9.2\mingw_64\bin'
MINGW_BIN='E:\qt\Tools\mingw1310_64\bin'
GXX='E:/qt/Tools/mingw1310_64/bin/g++.exe'
GCC='E:/qt/Tools/mingw1310_64/bin/gcc.exe'

mkdir -p build/dev

cmd.exe /c "set PATH=$QT_BIN;$MINGW_BIN;%PATH% && cd /d $BUILD && qmake.exe -r ..\..\chatroom.pro -spec win32-g++ CONFIG+=debug QMAKE_CXX=$GXX QMAKE_CC=$GCC QMAKE_LINK=$GXX && mingw32-make -j8"

echo "BUILD OK: $PROJ"
