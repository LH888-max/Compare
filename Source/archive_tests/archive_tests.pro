QT -= gui
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_archivecomparer

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_archivecomparer.cpp \
    ../src/archivecomparer.cpp

HEADERS += \
    ../src/archivecomparer.h
