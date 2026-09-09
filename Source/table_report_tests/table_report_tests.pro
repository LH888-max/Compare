QT -= gui
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_tablereport

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_tablereport.cpp \
    ../src/tablereport.cpp \
    ../src/tablecomparer.cpp

HEADERS += \
    ../src/tablereport.h \
    ../src/tablecomparer.h
