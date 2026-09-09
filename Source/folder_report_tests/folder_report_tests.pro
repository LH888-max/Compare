QT -= gui
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_folderreport

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_folderreport.cpp \
    ../src/folderreport.cpp \
    ../src/foldercomparer.cpp

HEADERS += \
    ../src/folderreport.h \
    ../src/foldercomparer.h
