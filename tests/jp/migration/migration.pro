QT = core testlib
CONFIG += console testcase c++17 link_pkgconfig
CONFIG -= app_bundle
TEMPLATE = app
TARGET = migration-test
PKGCONFIG += sqlite3
INCLUDEPATH += ../../../src
SOURCES += test_migration.cpp \
    ../../../src/jp/migration/quiterssmigration.cpp \
    ../../../src/database/pendingdatabase.cpp
HEADERS += ../../../src/jp/migration/quiterssmigration.h
