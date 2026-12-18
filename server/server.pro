QT       += core gui widgets network

CONFIG   += c++11
TEMPLATE  = app
TARGET    = chatserver

INCLUDEPATH += $$PWD/../common

SOURCES += \
    main.cpp \
    serverwindow.cpp \
    chatserver.cpp \
    clientsession.cpp \
    clientregistry.cpp

HEADERS += \
    serverwindow.h \
    chatserver.h \
    clientsession.h \
    clientregistry.h \
    ../common/protocol.h