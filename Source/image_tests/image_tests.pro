QT += gui
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_imagecomparer

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_imagecomparer.cpp \
    ../src/imagecomparer.cpp

HEADERS += \
    ../src/imagecomparer.h
