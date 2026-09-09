QT += widgets
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_tablecomparedialog

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_tablecomparedialog.cpp \
    ../src/tablecomparedialog.cpp \
    ../src/tablecomparethread.cpp \
    ../src/tablecomparer.cpp \
    ../src/tablereport.cpp

HEADERS += \
    ../src/tablecomparedialog.h \
    ../src/tablecomparethread.h \
    ../src/tablecomparer.h \
    ../src/tablereport.h
