QT += core
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = performance_benchmark

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    main.cpp \
    ../src/filecomparer.cpp

HEADERS += \
    ../src/filecomparer.h

win32:LIBS += psapi.lib
