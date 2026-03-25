#-------------------------------------------------
#
# Project created by QtCreator 2025-09-09T10:03:31
#
#-------------------------------------------------

QT       += core network

QT       -= gui

TARGET = prctest
CONFIG   += console
CONFIG   -= app_bundle

TEMPLATE = app


SOURCES += main.cpp  \
    processmanager.cpp

HEADERS +=  \
    processmanager.h

win32:LIBS += -lpsapi
