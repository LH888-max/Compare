QT -= gui
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_textcomparer

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_textcomparer.cpp \
    ../src/textcomparer.cpp

HEADERS += \
    ../src/textcomparer.h
