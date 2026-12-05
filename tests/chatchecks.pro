QT += testlib widgets network concurrent
CONFIG += c++17 testcase
TEMPLATE = app
TARGET = ChatChecks

HEADERS += ../common/protocol.h ../common/appearance.h \
    ../server/serverwindow.h ../server/serverworker.h \
    ../client/clientwindow.h ../client/clientthread.h
SOURCES += chatchecks.cpp ../server/serverwindow.cpp ../server/serverworker.cpp \
    ../client/clientwindow.cpp ../client/clientthread.cpp
