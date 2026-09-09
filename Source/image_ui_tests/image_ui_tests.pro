QT += widgets
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_imagecomparedialog

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_imagecomparedialog.cpp \
    ../src/imagecomparedialog.cpp \
    ../src/imagecomparethread.cpp \
    ../src/imagecomparer.cpp

HEADERS += \
    ../src/imagecomparedialog.h \
    ../src/imagecomparethread.h \
    ../src/imagecomparer.h
