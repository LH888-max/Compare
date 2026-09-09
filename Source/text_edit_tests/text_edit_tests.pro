QT += core
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_texteditfile

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_texteditfile.cpp \
    ../src/texteditfile.cpp

HEADERS += ../src/texteditfile.h
