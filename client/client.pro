QT += widgets network
CONFIG += c++17
TEMPLATE = app
TARGET = ChatClient

HEADERS += ../common/protocol.h ../common/appearance.h clientthread.h clientwindow.h
SOURCES += main.cpp clientthread.cpp clientwindow.cpp
