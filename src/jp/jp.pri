# 日本語版フォークの独自ソース
HEADERS += \
    $$PWD/articlestyle.h \
    $$PWD/articlestyleoption.h \
    $$PWD/articlestyler.h \
    $$PWD/directsites/directoption.h \
    $$PWD/directsites/directsites.h \
    $$PWD/duplicates/duplicategroups.h \
    $$PWD/duplicates/duplicatelist.h \
    $$PWD/duplicates/duplicatenews.h \
    $$PWD/duplicates/duplicateoption.h \
    $$PWD/exstore.h \
    $$PWD/feeddates/folderdates.h \
    $$PWD/feedschedule/folderschedule.h \
    $$PWD/feedsort/feedorder.h \
    $$PWD/feedsort/feedsortmenu.h \
    $$PWD/fulltext/articleextractor.h \
    $$PWD/fulltext/fulltext.h \
    $$PWD/fulltext/fulltextcleanup.h \
    $$PWD/fulltext/fulltextfetcher.h \
    $$PWD/fulltext/fulltextstore.h \
    $$PWD/imageblock.h \
    $$PWD/imagehosts.h \
    $$PWD/jpdefaults.h \
    $$PWD/migration/migrationdialog.h \
    $$PWD/migration/quiterssmigration.h \
    $$PWD/pinnedheader.h \
    $$PWD/webview/browserfeedfetcher.h \
    $$PWD/webview/browserfeeds.h \
    $$PWD/webview/feedbody.h \
    $$PWD/webview/verificationdialog.h \
    $$PWD/webview/verificationmark.h \
    $$PWD/webview/webviewsession.h
SOURCES += \
    $$PWD/articlestyle.cpp \
    $$PWD/articlestyleoption.cpp \
    $$PWD/directsites/directoption.cpp \
    $$PWD/directsites/directsites.cpp \
    $$PWD/duplicates/duplicategroups.cpp \
    $$PWD/duplicates/duplicatelist.cpp \
    $$PWD/duplicates/duplicatenews.cpp \
    $$PWD/duplicates/duplicateoption.cpp \
    $$PWD/exstore.cpp \
    $$PWD/feeddates/folderdates.cpp \
    $$PWD/feedschedule/folderschedule.cpp \
    $$PWD/feedsort/feedorder.cpp \
    $$PWD/feedsort/feedsortmenu.cpp \
    $$PWD/fulltext/articleextractor.cpp \
    $$PWD/fulltext/fulltext.cpp \
    $$PWD/fulltext/fulltextcleanup.cpp \
    $$PWD/fulltext/fulltextfetcher.cpp \
    $$PWD/fulltext/fulltextstore.cpp \
    $$PWD/imageblock.cpp \
    $$PWD/imagehosts.cpp \
    $$PWD/jpdefaults.cpp \
    $$PWD/migration/migrationdialog.cpp \
    $$PWD/migration/quiterssmigration.cpp \
    $$PWD/pinnedheader.cpp \
    $$PWD/webview/browserfeedfetcher.cpp \
    $$PWD/webview/browserfeeds.cpp \
    $$PWD/webview/feedbody.cpp \
    $$PWD/webview/verificationdialog.cpp \
    $$PWD/webview/verificationmark.cpp \
    $$PWD/webview/webviewsession.cpp

# 認証用ブラウザ（WebView2）。ローダのDLLは実行時に読み込む
win32-g++:contains(QT_ARCH, x86_64) {
  WEBVIEW2_DIR = $$clean_path($$PWD/../../3rdparty/webview2)
  DEFINES += JP_WEBVIEW2
  LIBS += -luuid
  # SDKのヘッダの警告は対象外にする
  QMAKE_CXXFLAGS += -isystem $$shell_quote($$WEBVIEW2_DIR)
  QMAKE_POST_LINK += $$QMAKE_COPY $$shell_quote($$shell_path($$WEBVIEW2_DIR/WebView2Loader.dll)) $$shell_quote($$shell_path($$DESTDIR/WebView2Loader.dll))
}