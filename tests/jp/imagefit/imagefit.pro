QT = core testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = imagefit-test
INCLUDEPATH += ../../../src
SOURCES += test_imagefit.cpp \
    ../../../src/jp/imagefit.cpp
HEADERS += ../../../src/jp/imagefit.h
