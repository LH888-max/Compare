QT += widgets
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_archivecomparedialog

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_archivecomparedialog.cpp \
    ../src/archivecomparedialog.cpp \
    ../src/archivecomparethread.cpp \
    ../src/archivecomparer.cpp

HEADERS += \
    ../src/archivecomparedialog.h \
    ../src/archivecomparethread.h \
    ../src/archivecomparer.h
