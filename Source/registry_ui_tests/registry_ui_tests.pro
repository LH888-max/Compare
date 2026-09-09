QT += widgets
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_registrycomparedialog

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_registrycomparedialog.cpp \
    ../src/registrycomparedialog.cpp \
    ../src/registrycomparethread.cpp \
    ../src/registrycomparer.cpp \
    ../src/registryreport.cpp \
    ../src/tablecomparer.cpp

HEADERS += \
    ../src/registrycomparedialog.h \
    ../src/registrycomparethread.h \
    ../src/registrycomparer.h \
    ../src/registryreport.h \
    ../src/tablecomparer.h
