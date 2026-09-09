QT -= gui
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_foldercopy

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_foldercopy.cpp \
    ../src/foldercopy.cpp

HEADERS += \
    ../src/foldercopy.h
