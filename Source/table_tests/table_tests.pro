QT -= gui
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_tablecomparer

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_tablecomparer.cpp \
    ../src/tablecomparer.cpp

HEADERS += \
    ../src/tablecomparer.h
