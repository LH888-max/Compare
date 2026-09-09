QT += core
QT -= gui

CONFIG += console c++14 no_batch
CONFIG -= app_bundle

TEMPLATE = app
TARGET = test_filesearcher

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_filesearcher.cpp \
    ../src/filesearcher.cpp \
    ../src/filereplacer.cpp

HEADERS += \
    ../src/filesearcher.h \
    ../src/filereplacer.h \
    ../src/maskedpattern.h
