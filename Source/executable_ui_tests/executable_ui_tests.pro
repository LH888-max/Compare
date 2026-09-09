QT += widgets
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_executablecomparedialog
VERSION = 2.3.4.5

QMAKE_TARGET_COMPANY = BinaryFileComparer Tests
QMAKE_TARGET_PRODUCT = Executable Dialog Fixture
QMAKE_TARGET_DESCRIPTION = Executable dialog fixture
QMAKE_TARGET_COPYRIGHT = Copyright 2026

msvc:QMAKE_CXXFLAGS += /utf-8
win32:LIBS += version.lib

INCLUDEPATH += ../src

SOURCES += \
    test_executablecomparedialog.cpp \
    ../src/executablecomparedialog.cpp \
    ../src/executablecomparethread.cpp \
    ../src/executablecomparer.cpp \
    ../src/executablereport.cpp

HEADERS += \
    ../src/executablecomparedialog.h \
    ../src/executablecomparethread.h \
    ../src/executablecomparer.h \
    ../src/executablereport.h
