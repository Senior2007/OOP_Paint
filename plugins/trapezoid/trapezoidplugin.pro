QT += core gui widgets

TEMPLATE = lib
CONFIG += plugin c++17
TARGET = trapezoidplugin

SOURCES += \
    ../../shape.cpp \
    trapezoidplugin.cpp

HEADERS += ../../shape.h

INCLUDEPATH += ../..

DESTDIR = .
