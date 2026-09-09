QT -= gui
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_demscanner

INCLUDEPATH += ../src

SOURCES += \
    test_demscanner.cpp \
    ../src/demscanner.cpp

HEADERS += \
    ../src/demscanner.h
