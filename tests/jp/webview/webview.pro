QT = core testlib sql
CONFIG += console testcase c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = webview-test
INCLUDEPATH += ../../../src
SOURCES += test_webview.cpp \
    ../../../src/jp/webview/feedbody.cpp \
    ../../../src/jp/exstore.cpp
HEADERS += \
    ../../../src/jp/webview/feedbody.h \
    ../../../src/jp/exstore.h
