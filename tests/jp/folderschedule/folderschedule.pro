QT = core sql testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = folderschedule-test
INCLUDEPATH += ../../../src
SOURCES += test_folderschedule.cpp \
    ../../../src/jp/feedschedule/folderschedule.cpp
HEADERS += ../../../src/jp/feedschedule/folderschedule.h
