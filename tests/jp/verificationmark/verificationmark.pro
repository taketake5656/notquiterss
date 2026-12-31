QT = core gui widgets testlib
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = verificationmark-test
INCLUDEPATH += ../../../src
SOURCES += test_verificationmark.cpp \
    ../../../src/jp/webview/verificationmark.cpp \
    ../../../src/feeds/feedhealth.cpp
HEADERS += \
    ../../../src/jp/webview/verificationmark.h \
    ../../../src/feeds/feedhealth.h
