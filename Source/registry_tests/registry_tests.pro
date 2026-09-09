QT += core

CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_registrycomparer

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_registrycomparer.cpp \
    ../src/registrycomparer.cpp \
    ../src/registryreport.cpp \
    ../src/tablecomparer.cpp

HEADERS += \
    ../src/registrycomparer.h \
    ../src/registryreport.h \
    ../src/tablecomparer.h
