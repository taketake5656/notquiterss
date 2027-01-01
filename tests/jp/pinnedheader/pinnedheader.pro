QT = core gui widgets testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = pinnedheader-test
INCLUDEPATH += ../../../src
DEFINES += TEMPLATE_DIR=\\\"$$PWD/../../../resources/embedded/html\\\"
SOURCES += test_pinnedheader.cpp \
    ../../../src/jp/pinnedheader.cpp
HEADERS += ../../../src/jp/pinnedheader.h
