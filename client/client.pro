QT       += core gui widgets network

CONFIG   += c++11
TEMPLATE  = app
TARGET    = chatclient

INCLUDEPATH += $$PWD/../common

SOURCES += \
    main.cpp \
    clientwindow.cpp \
    networkworker.cpp

HEADERS += \
    clientwindow.h \
    networkworker.h \
    ../common/protocol.h