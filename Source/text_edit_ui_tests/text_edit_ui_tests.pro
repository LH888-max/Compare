QT += widgets
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_texteditdialog

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_texteditdialog.cpp \
    ../src/texteditdialog.cpp \
    ../src/texteditfile.cpp \
    ../src/textcomparer.cpp

HEADERS += \
    ../src/texteditdialog.h \
    ../src/texteditfile.h \
    ../src/textcomparer.h
