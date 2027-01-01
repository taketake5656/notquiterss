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
isEmpty(PYTHON): PYTHON = python3
!system($$shell_quote($$PYTHON) $$shell_quote($$PWD/../../../scripts/generate-project.py) --source $$shell_quote($$PWD/../../..) --output $$shell_quote($$OUT_PWD/generated)): error("Project metadata generation failed")
INCLUDEPATH += $$OUT_PWD/generated
