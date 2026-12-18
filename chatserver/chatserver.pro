QT += core gui widgets network

TEMPLATE = app
TARGET = chatserver
CONFIG += c++17

INCLUDEPATH += ../common
DEPENDPATH += ../common

SOURCES += \
    main.cpp \
    serverwindow.cpp \
    chatserver.cpp \
    clientsession.cpp \
    messagetask.cpp

HEADERS += \
    serverwindow.h \
    chatserver.h \
    clientsession.h \
    messagetask.h \
    ../common/protocol.h
