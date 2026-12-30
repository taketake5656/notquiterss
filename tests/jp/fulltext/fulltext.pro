QT = core network sql testlib
greaterThan(QT_MAJOR_VERSION, 5): QT += core5compat
CONFIG += console testcase c++17 link_pkgconfig
CONFIG -= app_bundle
PKGCONFIG += libxml-2.0
TEMPLATE = app
TARGET = fulltext-test
include(../../../3rdparty/sqlite.pri)
INCLUDEPATH += ../../../src
SOURCES += test_fulltext.cpp \
    ../../../src/jp/fulltext/articleextractor.cpp \
    ../../../src/jp/fulltext/fulltextstore.cpp
HEADERS += ../../../src/jp/fulltext/articleextractor.h \
    ../../../src/jp/fulltext/fulltextstore.h
