QT += widgets
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_foldercomparedialog

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_foldercomparedialog.cpp \
    ../src/foldercomparedialog.cpp \
    ../src/foldercomparethread.cpp \
    ../src/foldercomparer.cpp \
    ../src/folderreport.cpp \
    ../src/foldercopy.cpp \
    ../src/foldercopythread.cpp \
    ../src/foldersync.cpp

HEADERS += \
    ../src/foldercomparedialog.h \
    ../src/foldercomparethread.h \
    ../src/foldercomparer.h \
    ../src/folderreport.h \
    ../src/foldercopy.h \
    ../src/foldercopythread.h \
    ../src/foldersync.h
