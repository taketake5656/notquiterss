// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/exstore.h"
#include "jp/webview/feedbody.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStringEncoder>
#include <QtTest>

class WebViewTest : public QObject
{
  Q_OBJECT
private slots:
  void isFeed_data()
  {
    QTest::addColumn<QByteArray>("data");
    QTest::addColumn<bool>("expected");
    QTest::newRow("rss") << QByteArray("<?xml version=\"1.0\"?>\n<rss version=\"2.0\">") << true;
    QTest::newRow("atom") << QByteArray("<feed xmlns=\"http://www.w3.org/2005/Atom\">") << true;
    QTest::newRow("rdf") << QByteArray("<?xml version=\"1.0\"?><rdf:RDF xmlns:rdf=\"x\">") << true;
    QTest::newRow("bom") << QByteArray("\xEF\xBB\xBF<?xml version=\"1.0\"?><rss>") << true;
    QTest::newRow("comment and stylesheet")
        << QByteArray("<?xml version=\"1.0\"?><!-- <html> --><?xml-stylesheet href=\"a.xsl\"?>\n<rss>") << true;
    QTest::newRow("doctype") << QByteArray("<?xml version=\"1.0\"?><!DOCTYPE rss [<!ENTITY a \"b\">]><rss>") << true;
    QStringEncoder utf16(QStringEncoder::Utf16LE, QStringEncoder::Flag::WriteBom);
    const QByteArray wide = utf16(QStringLiteral("<?xml version=\"1.0\"?><rss version=\"2.0\">"));
    QTest::newRow("utf-16") << wide << true;
    QTest::newRow("html") << QByteArray("<!DOCTYPE html><html><body>&lt;rss&gt; <rss></body>") << false;
    QTest::newRow("html comment") << QByteArray("<!-- <rss> --><html>") << false;
    QTest::newRow("feed prefix") << QByteArray("<feedback>") << false;
    QTest::newRow("text") << QByteArray("rss") << false;
    QTest::newRow("empty") << QByteArray() << false;
  }
  void isFeed()
  {
    QFETCH(QByteArray, data);
    QFETCH(bool, expected);
    QCOMPARE(FeedBody::isFeed(data), expected);
  }

  void isWebPage_data()
  {
    QTest::addColumn<QByteArray>("data");
    QTest::addColumn<bool>("expected");
    QTest::newRow("html5") << QByteArray("\n<!doctype html><html>") << true;
    QTest::newRow("xhtml") << QByteArray("<?xml version=\"1.0\"?><!DOCTYPE html PUBLIC \"x\" \"y\">\n<html>") << true;
    QTest::newRow("no doctype") << QByteArray("<!-- a --><HTML lang=\"ja\">") << true;
    QTest::newRow("bom") << QByteArray("\xEF\xBB\xBF<!DOCTYPE html>") << true;
    QTest::newRow("rss") << QByteArray("<?xml version=\"1.0\"?><rss><channel><description>&lt;html&gt; <html></description>") << false;
    QTest::newRow("html in comment") << QByteArray("<!-- <html> --><rss>") << false;
    QTest::newRow("header element") << QByteArray("<header>") << false;
    QTest::newRow("text") << QByteArray("html") << false;
    QTest::newRow("empty") << QByteArray() << false;
  }
  void isWebPage()
  {
    QFETCH(QByteArray, data);
    QFETCH(bool, expected);
    QCOMPARE(FeedBody::isWebPage(data), expected);
  }

  void charset()
  {
    QCOMPARE(FeedBody::charset("application/rss+xml; charset=UTF-8"), QString("UTF-8"));
    QCOMPARE(FeedBody::charset("text/xml;Charset=\"Shift_JIS\"; x=y"), QString("Shift_JIS"));
    QCOMPARE(FeedBody::charset("text/xml"), QString());
  }

  void sameSite_data()
  {
    QTest::addColumn<QString>("feed");
    QTest::addColumn<QString>("target");
    QTest::addColumn<bool>("expected");
    QTest::newRow("same") << "https://example.com/feed" << "https://example.com/feed/" << true;
    QTest::newRow("www") << "https://example.com/feed" << "https://www.example.com/feed" << true;
    QTest::newRow("case") << "https://Example.com/feed" << "https://example.com/feed" << true;
    QTest::newRow("upgrade") << "http://example.com/feed" << "https://example.com/feed" << true;
    QTest::newRow("downgrade") << "https://example.com/feed" << "http://example.com/feed" << false;
    QTest::newRow("subdomain") << "https://example.com/feed" << "https://login.example.com/" << false;
    QTest::newRow("suffix") << "https://example.com/feed" << "https://example.com.evil.test/" << false;
    QTest::newRow("userinfo") << "https://example.com/feed" << "https://example.com@evil.test/" << false;
    QTest::newRow("port") << "https://example.com/feed" << "https://example.com:8443/feed" << false;
    QTest::newRow("file") << "https://example.com/feed" << "file:///C:/feed.xml" << false;
    QTest::newRow("script") << "https://example.com/feed" << "javascript:alert(1)" << false;
  }
  void sameSite()
  {
    QFETCH(QString, feed);
    QFETCH(QString, target);
    QFETCH(bool, expected);
    QCOMPARE(FeedBody::sameSite(QUrl(feed), QUrl(target)), expected);
  }

  void exStore()
  {
    {
      QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "test");
      db.setDatabaseName(":memory:");
      QVERIFY(db.open());
      QSqlQuery q(db);
      QVERIFY(q.exec("CREATE TABLE feeds_ex(id integer primary key, feedId integer, name varchar, value varchar)"));
      QVERIFY(q.exec("INSERT INTO feeds_ex(feedId, name, value) VALUES (1, 'lastUpdateAttempt', 'x'), "
                     "(1, 'jp.fetchMode', 'a'), (1, 'jp.fetchMode', 'b'), (2, 'jp.fetchMode', 'c')"));

      // 重複した行があっても1つにまとめ、他のデータには触れない
      QVERIFY(ExStore::setFeedValue(db, 1, "jp.fetchMode", "webview"));
      QCOMPARE(ExStore::feedValue(db, 1, "jp.fetchMode"), QString("webview"));
      QVERIFY(q.exec("SELECT count(*) FROM feeds_ex WHERE feedId=1 AND name='jp.fetchMode'") && q.next());
      QCOMPARE(q.value(0).toInt(), 1);
      QCOMPARE(ExStore::feedValue(db, 2, "jp.fetchMode"), QString("c"));
      q.finish();

      QVERIFY(ExStore::setFeedValue(db, 1, "jp.fetchMode", {}));
      QCOMPARE(ExStore::feedValue(db, 1, "jp.fetchMode"), QString());
      QCOMPARE(ExStore::feedValue(db, 1, "lastUpdateAttempt"), QString("x"));
    }
    QSqlDatabase::removeDatabase("test");
  }
};

QTEST_GUILESS_MAIN(WebViewTest)
#include "test_webview.moc"
