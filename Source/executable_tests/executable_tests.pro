QT += core
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_executablecomparer
VERSION = 1.2.3.4

QMAKE_TARGET_COMPANY = BinaryFileComparer Tests
QMAKE_TARGET_PRODUCT = Executable Comparer Fixture
QMAKE_TARGET_DESCRIPTION = Executable compare fixture A
QMAKE_TARGET_COPYRIGHT = Copyright 2026

msvc:QMAKE_CXXFLAGS += /utf-8
win32:LIBS += version.lib

INCLUDEPATH += ../src

SOURCES += \
    test_executablecomparer.cpp \
    ../src/executablecomparer.cpp

HEADERS += \
    ../src/executablecomparer.h
