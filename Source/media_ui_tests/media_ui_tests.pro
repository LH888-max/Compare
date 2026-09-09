QT += widgets
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_mediacomparedialog

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_mediacomparedialog.cpp \
    ../src/mediacomparedialog.cpp \
    ../src/mediacomparethread.cpp \
    ../src/mediacomparer.cpp \
    ../src/mediareport.cpp

HEADERS += \
    ../src/mediacomparedialog.h \
    ../src/mediacomparethread.h \
    ../src/mediacomparer.h \
    ../src/mediareport.h
