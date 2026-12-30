QT = core xml sql testlib
greaterThan(QT_MAJOR_VERSION, 5): QT += core5compat
CONFIG += console testcase c++17 link_pkgconfig
CONFIG -= app_bundle
PKGCONFIG += libxml-2.0
TEMPLATE = app
TARGET = duplicates-test
include(../../../3rdparty/sqlite.pri)
INCLUDEPATH += ../../../src
SOURCES += test_duplicates.cpp \
    ../../../src/jp/duplicates/duplicatenews.cpp \
    ../../../src/feeds/update/feedxml.cpp \
    ../../../src/feeds/update/feedhtml.cpp
HEADERS += ../../../src/jp/duplicates/duplicatenews.h
