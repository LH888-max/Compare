QT += widgets
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_textcomparedialog

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_textcomparedialog.cpp \
    ../src/textcomparedialog.cpp \
    ../src/textcomparethread.cpp \
    ../src/textcomparer.cpp \
    ../src/texteditdialog.cpp \
    ../src/texteditfile.cpp \
    ../src/textreport.cpp

HEADERS += \
    ../src/textcomparedialog.h \
    ../src/textcomparethread.h \
    ../src/textcomparer.h \
    ../src/texteditdialog.h \
    ../src/texteditfile.h \
    ../src/textreport.h
