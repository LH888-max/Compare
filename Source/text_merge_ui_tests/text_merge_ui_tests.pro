QT += widgets
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_textmergedialog

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_textmergedialog.cpp \
    ../src/textmergedialog.cpp \
    ../src/textmergethread.cpp \
    ../src/textmerger.cpp

HEADERS += \
    ../src/textmergedialog.h \
    ../src/textmergethread.h \
    ../src/textmerger.h
