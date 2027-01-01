QT = core sql testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = folderdates-test
INCLUDEPATH += ../../../src
SOURCES += test_folderdates.cpp \
    ../../../src/jp/feeddates/folderdates.cpp
HEADERS += ../../../src/jp/feeddates/folderdates.h
