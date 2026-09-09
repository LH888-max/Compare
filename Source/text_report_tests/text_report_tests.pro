QT -= gui
CONFIG += console c++14 no_batch
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_textreport

msvc:QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += ../src

SOURCES += \
    test_textreport.cpp \
    ../src/textreport.cpp \
    ../src/textcomparer.cpp

HEADERS += \
    ../src/textreport.h \
    ../src/textcomparer.h
