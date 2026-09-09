QT -= gui
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_comparesession

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_comparesession.cpp \
    ../src/comparesession.cpp

HEADERS += \
    ../src/comparesession.h
