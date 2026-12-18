QT += core gui widgets network

TEMPLATE = app
TARGET = chatclient
CONFIG += c++17

INCLUDEPATH += ../common
DEPENDPATH += ../common

SOURCES += \
    main.cpp \
    chatclient.cpp \
    clientwindow.cpp

HEADERS += \
    chatclient.h \
    clientwindow.h \
    ../common/protocol.h
