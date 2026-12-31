QT = core sql testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = feedsort-test
INCLUDEPATH += ../../../src
SOURCES += test_feedsort.cpp \
    ../../../src/jp/feedsort/feedorder.cpp \
    ../../../src/feeds/feedcounters.cpp
HEADERS += ../../../src/jp/feedsort/feedorder.h
