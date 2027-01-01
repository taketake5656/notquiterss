// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/directsites/directsites.h"

#include <QSqlQuery>
#include <QtTest>

class DirectSitesTest : public QObject
{
  Q_OBJECT
  QSqlDatabase db_;

  static QNetworkProxy route(const QString &url)
  {
    return QNetworkProxyFactory::proxyForQuery(QNetworkProxyQuery(QUrl(url))).value(0);
  }
  int saved()
  {
    QSqlQuery q(db_);
    return q.exec("SELECT count(*) FROM feeds_ex WHERE name='jp.directConnection'") && q.next() ? q.value(0).toInt() : -1;
  }
private slots:
  void init()
  {
    db_ = QSqlDatabase::addDatabase("QSQLITE");
    db_.setDatabaseName(":memory:");
    QVERIFY(db_.open());
    QSqlQuery q(db_);
    QVERIFY(q.exec("CREATE TABLE feeds(id integer primary key, xmlUrl varchar)"));
    QVERIFY(q.exec("CREATE TABLE feeds_ex(id integer primary key, feedId integer, name varchar, value varchar)"));
    QVERIFY(q.exec("INSERT INTO feeds VALUES(1,'https://example.com/feed'),(2,'https://www.example.com/other'),"
                   "(3,'https://another.test/feed'),(4,NULL)"));
    DirectSites::load(db_);
  }
  void cleanup()
  {
    db_ = {};
    QSqlDatabase::removeDatabase(QSqlDatabase::defaultConnection);
  }

  void sharesSettingAcrossSite()
  {
    QVERIFY(!DirectSites::contains(QUrl("https://example.com/")));
    QVERIFY(DirectSites::set(db_, 1, true));
    QVERIFY(DirectSites::set(db_, 2, true));
    QVERIFY(DirectSites::contains(QUrl("https://WWW.example.com/image.png")));
    QVERIFY(!DirectSites::contains(QUrl("https://cdn.example.com/")));
    QVERIFY(!DirectSites::contains(QUrl("https://example.com.evil.test/")));
    QVERIFY(!DirectSites::contains(QUrl("https://example.com@evil.test/")));
    QVERIFY(!DirectSites::contains(QUrl()));
    QCOMPARE(saved(), 2);
    QVERIFY(DirectSites::set(db_, 1, false));
    QCOMPARE(saved(), 0);
    QVERIFY(!DirectSites::contains(QUrl("https://example.com/")));
  }

  void keepsOtherSites()
  {
    QVERIFY(DirectSites::set(db_, 1, true));
    QVERIFY(DirectSites::set(db_, 3, true));
    QVERIFY(DirectSites::set(db_, 2, false));
    QVERIFY(!DirectSites::contains(QUrl("https://example.com/")));
    QVERIFY(DirectSites::contains(QUrl("https://another.test/")));
  }

  void followsUrlChangeAndDeletion()
  {
    QVERIFY(DirectSites::set(db_, 1, true));
    QSqlQuery q(db_);
    QVERIFY(q.exec("UPDATE feeds SET xmlUrl='https://moved.test/feed' WHERE id=1"));
    DirectSites::load(db_);
    QVERIFY(!DirectSites::contains(QUrl("https://example.com/")));
    QVERIFY(DirectSites::contains(QUrl("https://moved.test/")));
    QVERIFY(q.exec("DELETE FROM feeds WHERE id=1"));
    DirectSites::load(db_);
    QVERIFY(!DirectSites::contains(QUrl("https://moved.test/")));
  }

  void routesRequests()
  {
    const QNetworkProxy proxy(QNetworkProxy::HttpProxy, "192.0.2.1", 8118);
    DirectSites::installProxy(proxy);
    QCOMPARE(route("https://example.com/feed"), proxy);
    QVERIFY(DirectSites::set(db_, 1, true));
    QCOMPARE(route("https://example.com/image.png").type(), QNetworkProxy::NoProxy);
    QCOMPARE(route("https://another.test/feed"), proxy);
    DirectSites::installProxy(QNetworkProxy::NoProxy);
    QCOMPARE(route("https://another.test/feed").type(), QNetworkProxy::NoProxy);
  }
};

QTEST_GUILESS_MAIN(DirectSitesTest)
#include "test_directsites.moc"
