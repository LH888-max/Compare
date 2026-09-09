QT -= gui
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_foldersync

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_foldersync.cpp \
    ../src/foldersync.cpp \
    ../src/foldercomparer.cpp \
    ../src/foldercopy.cpp

HEADERS += \
    ../src/foldersync.h \
    ../src/foldercomparer.h \
    ../src/foldercopy.h
