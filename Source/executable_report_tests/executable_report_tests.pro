QT += core
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_executablereport

msvc:QMAKE_CXXFLAGS += /utf-8
win32:LIBS += version.lib

INCLUDEPATH += ../src

SOURCES += \
    test_executablereport.cpp \
    ../src/executablereport.cpp \
    ../src/executablecomparer.cpp

HEADERS += \
    ../src/executablecomparer.h \
    ../src/executablereport.h
