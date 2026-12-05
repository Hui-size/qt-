QT += widgets network concurrent
CONFIG += c++17
TEMPLATE = app
TARGET = ChatServer

HEADERS += ../common/protocol.h ../common/appearance.h serverworker.h serverwindow.h
SOURCES += main.cpp serverworker.cpp serverwindow.cpp
