QT += core
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_textmerger

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_textmerger.cpp \
    ../src/textmerger.cpp

HEADERS += ../src/textmerger.h
