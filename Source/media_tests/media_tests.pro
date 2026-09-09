QT += core
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_mediacomparer

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_mediacomparer.cpp \
    ../src/mediacomparer.cpp \
    ../src/mediareport.cpp

HEADERS += \
    ../src/mediacomparer.h \
    ../src/mediareport.h
