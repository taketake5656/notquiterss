QT = core network testlib sql
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = directsites-test
INCLUDEPATH += ../../../src
SOURCES += test_directsites.cpp \
    ../../../src/jp/directsites/directsites.cpp \
    ../../../src/jp/exstore.cpp
HEADERS += \
    ../../../src/jp/directsites/directsites.h \
    ../../../src/jp/exstore.h
