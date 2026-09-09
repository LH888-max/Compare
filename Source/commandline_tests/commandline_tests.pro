QT += core gui
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_commandline

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_commandline.cpp \
    ../src/commandline.cpp \
    ../src/filecomparer.cpp \
    ../src/textcomparer.cpp \
    ../src/textmerger.cpp \
    ../src/textreport.cpp \
    ../src/tablecomparer.cpp \
    ../src/tablereport.cpp \
    ../src/executablecomparer.cpp \
    ../src/executablereport.cpp \
    ../src/mediacomparer.cpp \
    ../src/mediareport.cpp \
    ../src/registrycomparer.cpp \
    ../src/registryreport.cpp \
    ../src/foldercomparer.cpp \
    ../src/folderreport.cpp \
    ../src/imagecomparer.cpp \
    ../src/archivecomparer.cpp

HEADERS += \
    ../src/appversion.h \
    ../src/commandline.h \
    ../src/filecomparer.h \
    ../src/textcomparer.h \
    ../src/textmerger.h \
    ../src/textreport.h \
    ../src/tablecomparer.h \
    ../src/tablereport.h \
    ../src/executablecomparer.h \
    ../src/executablereport.h \
    ../src/mediacomparer.h \
    ../src/mediareport.h \
    ../src/registrycomparer.h \
    ../src/registryreport.h \
    ../src/foldercomparer.h \
    ../src/folderreport.h \
    ../src/imagecomparer.h \
    ../src/archivecomparer.h

win32:LIBS += version.lib
