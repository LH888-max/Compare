QT += widgets

CONFIG += c++20 no_batch
TEMPLATE = app
TARGET = Compare
DESTDIR = ../bin
VERSION = 3.77.0.0

QMAKE_TARGET_COMPANY = 李昊
QMAKE_TARGET_PRODUCT = Compare
QMAKE_TARGET_DESCRIPTION = Large binary file comparison tool
QMAKE_TARGET_COPYRIGHT = Copyright 2026

RC_ICONS = ../assets/app_icon.ico

msvc:QMAKE_CXXFLAGS += /utf-8
win32:LIBS += version.lib

INCLUDEPATH += ../src

SOURCES += \
    main.cpp \
    ../src/comparethread.cpp \
    ../src/commandline.cpp \
    ../src/explorerintegration.cpp \
    ../src/comparewindow.cpp \
    ../src/diagnosticreport.cpp \
    ../src/comparesession.cpp \
    ../src/diffoverviewwidget.cpp \
    ../src/filesearcher.cpp \
    ../src/filesearchthread.cpp \
    ../src/filereplacer.cpp \
    ../src/filereplacethread.cpp \
    ../src/filecomparer.cpp \
    ../src/foldercomparer.cpp \
    ../src/foldercomparethread.cpp \
    ../src/foldercomparedialog.cpp \
    ../src/helpdialog.cpp \
    ../src/hexviewwidget.cpp \
    ../src/third_party/qhexedit2/chunks.cpp \
    ../src/third_party/qhexedit2/commands.cpp \
    ../src/folderreport.cpp \
    ../src/foldercopy.cpp \
    ../src/foldercopythread.cpp \
    ../src/foldersync.cpp \
    ../src/textcomparer.cpp \
    ../src/texteditfile.cpp \
    ../src/texteditdialog.cpp \
    ../src/textmerger.cpp \
    ../src/textmergethread.cpp \
    ../src/textmergedialog.cpp \
    ../src/textcomparethread.cpp \
    ../src/textcomparedialog.cpp \
    ../src/textreport.cpp \
    ../src/imagecomparer.cpp \
    ../src/imagecomparethread.cpp \
    ../src/imagecomparedialog.cpp \
    ../src/archivecomparer.cpp \
    ../src/archivecomparethread.cpp \
    ../src/archivecomparedialog.cpp \
    ../src/tablecomparer.cpp \
    ../src/tablecomparethread.cpp \
    ../src/tablecomparedialog.cpp \
    ../src/tablereport.cpp \
    ../src/executablecomparer.cpp \
    ../src/executablecomparethread.cpp \
    ../src/executablecomparedialog.cpp \
    ../src/executablereport.cpp \
    ../src/mediacomparer.cpp \
    ../src/mediacomparethread.cpp \
    ../src/mediacomparedialog.cpp \
    ../src/mediareport.cpp \
    ../src/registrycomparer.cpp \
    ../src/registrycomparethread.cpp \
    ../src/registrycomparedialog.cpp \
    ../src/registryreport.cpp

HEADERS += \
    ../src/appversion.h \
    ../src/comparethread.h \
    ../src/commandline.h \
    ../src/explorerintegration.h \
    ../src/comparewindow.h \
    ../src/diagnosticreport.h \
    ../src/comparesession.h \
    ../src/diffoverviewwidget.h \
    ../src/filesearcher.h \
    ../src/filesearchthread.h \
    ../src/filereplacer.h \
    ../src/filereplacethread.h \
    ../src/maskedpattern.h \
    ../src/filecomparer.h \
    ../src/foldercomparer.h \
    ../src/foldercomparethread.h \
    ../src/foldercomparedialog.h \
    ../src/helpdialog.h \
    ../src/hexviewwidget.h \
    ../src/third_party/qhexedit2/chunks.h \
    ../src/third_party/qhexedit2/commands.h \
    ../src/folderreport.h \
    ../src/foldercopy.h \
    ../src/foldercopythread.h \
    ../src/foldersync.h \
    ../src/textcomparer.h \
    ../src/texteditfile.h \
    ../src/texteditdialog.h \
    ../src/textmerger.h \
    ../src/textmergethread.h \
    ../src/textmergedialog.h \
    ../src/textcomparethread.h \
    ../src/textcomparedialog.h \
    ../src/textreport.h \
    ../src/imagecomparer.h \
    ../src/imagecomparethread.h \
    ../src/imagecomparedialog.h \
    ../src/archivecomparer.h \
    ../src/archivecomparethread.h \
    ../src/archivecomparedialog.h \
    ../src/tablecomparer.h \
    ../src/tablecomparethread.h \
    ../src/tablecomparedialog.h \
    ../src/tablereport.h \
    ../src/executablecomparer.h \
    ../src/executablecomparethread.h \
    ../src/executablecomparedialog.h \
    ../src/executablereport.h \
    ../src/mediacomparer.h \
    ../src/mediacomparethread.h \
    ../src/mediacomparedialog.h \
    ../src/mediareport.h \
    ../src/registrycomparer.h \
    ../src/registrycomparethread.h \
    ../src/registrycomparedialog.h \
    ../src/registryreport.h

RESOURCES += \
    compare_resources.qrc
