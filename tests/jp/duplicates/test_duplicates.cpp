// SPDX-License-Identifier: GPL-3.0-or-later
#include <QtTest>
#include <QSqlError>

#include "jp/duplicates/duplicatenews.h"
#include "sqlitedriver.h"

using DuplicateNews::Article;

namespace {
Article article(int id, const QString &link, const QString &published = QStringLiteral("2026-12-30T10:00:00"),
                bool unread = true, bool starred = false, const QString &title = {})
{
  Article a;
  a.id = id;
  a.feedId = 1;
  a.link = link;
  a.title = title;
  a.published = published;
  a.unread = unread;
  a.starred = starred;
  return a;
}

DuplicateNews::Groups groupAll(const QVector<Article> &articles, bool byTitle = false, const QSet<int> &preferred = {}, int current = 0)
{
  return DuplicateNews::group(articles, byTitle, preferred, current, [](const Article &) { return true; });
}
}

class DuplicatesTest : public QObject
{
  Q_OBJECT

  QSqlDatabase db_;

  void insert(int id, int feedId, const QString &link, int read, int deleted = 0,
              const QString &title = QStringLiteral("t"))
  {
    QSqlQuery q(db_);
    QVERIFY(q.prepare("INSERT INTO news(id, feedId, link_href, title, published, label, read, new, starred, deleted) "
                      "VALUES(?, ?, ?, ?, '2026-12-30T10:00:00', '', ?, 1, 0, ?)"));
    for (const QVariant &v : QVariantList{id, feedId, link, title, read, deleted}) q.addBindValue(v);
    QVERIFY2(q.exec(), qPrintable(q.lastError().text()));
  }

  int readState(int id)
  {
    QSqlQuery q(db_);
    return q.exec(QStringLiteral("SELECT read FROM news WHERE id=%1").arg(id)) && q.next() ? q.value(0).toInt() : -1;
  }

private slots:
  void initTestCase()
  {
    db_ = QSqlDatabase::addDatabase(new SQLiteDriver(), "duplicates");
    db_.setDatabaseName(":memory:");
    QVERIFY(db_.open());
  }

  void init()
  {
    QSqlQuery q(db_);
    QVERIFY(q.exec("DROP TABLE IF EXISTS news"));
    QVERIFY(q.exec("DROP TABLE IF EXISTS feeds"));
    QVERIFY(q.exec("CREATE TABLE news(id INTEGER PRIMARY KEY, feedId INTEGER, link_href varchar, link_alternate varchar, "
                   "title varchar, published varchar, label varchar, read integer, new integer, starred integer, deleted integer)"));
    QVERIFY(q.exec("CREATE INDEX idx_news_link ON news(link_href, feedId) WHERE link_href<>''"));
    QVERIFY(q.exec("CREATE TABLE feeds(id INTEGER PRIMARY KEY, xmlUrl varchar, htmlUrl varchar)"));
    QVERIFY(q.exec("INSERT INTO feeds VALUES(1, 'https://a.example/feed', 'https://a.example/blog'), "
                   "(2, 'https://b.example/feed', 'https://b.example/')"));
  }

  void cleanupTestCase()
  {
    db_.close();
    db_ = QSqlDatabase();
    QSqlDatabase::removeDatabase("duplicates");
  }

  void sameKey_data()
  {
    QTest::addColumn<QString>("a");
    QTest::addColumn<QString>("b");
    QTest::addColumn<bool>("same");
    const QString base = "https://example.com/news/1";
    QTest::newRow("utm") << base << base + "?utm_source=rss&utm_medium=feed" << true;
    QTest::newRow("fbclid") << base + "?id=5" << base + "?fbclid=x&id=5" << true;
    QTest::newRow("gclid") << base + "?id=5&gclid=y" << base + "?id=5" << true;
    QTest::newRow("fragment") << base << base + "#comments" << true;
    QTest::newRow("host case") << base << "https://EXAMPLE.com/news/1" << true;
    QTest::newRow("scheme") << base << "http://example.com/news/1" << true;
    QTest::newRow("query differs") << base + "?id=5" << base + "?id=6" << false;
    QTest::newRow("path differs") << base << "https://example.com/news/10" << false;
    QTest::newRow("path case") << base << "https://example.com/News/1" << false;
    QTest::newRow("other parameter kept") << base << base + "?ref=top" << false;
    QTest::newRow("youtube") << "https://www.youtube.com/watch?v=aaa" << "https://www.youtube.com/watch?v=AAA" << false;
    QTest::newRow("port") << base << "https://example.com:8443/news/1" << false;
  }

  void sameKey()
  {
    QFETCH(QString, a);
    QFETCH(QString, b);
    QFETCH(bool, same);
    QVERIFY(!DuplicateNews::key(a).isEmpty());
    QCOMPARE(DuplicateNews::key(a) == DuplicateNews::key(b), same);
  }

  void unusableLinks()
  {
    for (const char *link : {"", "https://example.com", "https://example.com/", "https://example.com/?utm_source=rss",
                             "https://example.com/#top", "/relative/1", "tag:example.com,2026:1", "mailto:a@example.com"})
      QVERIFY2(DuplicateNews::key(link).isEmpty(), link);
    QVERIFY(!DuplicateNews::key("https://example.com/?p=12").isEmpty());
  }

  void representativeOrder()
  {
    const QString link = "https://example.com/1";
    // 最も早く公開された記事
    auto groups = groupAll({article(1, link, "2026-12-30T12:00:00"), article(2, link, "2026-12-30T11:00:00"),
                            article(3, "https://example.com/2")});
    QCOMPARE(groups.hidden.size(), 1);
    QCOMPARE(groups.representative.value(1), 2);
    QVERIFY(!groups.representative.contains(3));
    // スター付き
    groups = groupAll({article(1, link, "2026-12-30T12:00:00", true, true), article(2, link, "2026-12-30T11:00:00")});
    QCOMPARE(groups.representative.value(2), 1);
    // 既読の陰に未読を隠さない
    groups = groupAll({article(1, link, "2026-12-30T10:00:00", false, true), article(2, link, "2026-12-30T11:00:00")});
    QCOMPARE(groups.representative.value(1), 2);
    // 開いている記事。ただし未読を先にする
    groups = groupAll({article(1, link, "2026-12-30T10:00:00", false), article(2, link, "2026-12-30T11:00:00", false)}, false, {}, 2);
    QCOMPARE(groups.representative.value(1), 2);
    groups = groupAll({article(1, link), article(2, link, "2026-12-30T11:00:00", false)}, false, {}, 2);
    QCOMPARE(groups.representative.value(2), 1);
    // 一覧から選んだ記事
    groups = groupAll({article(1, link), article(2, link), article(3, link)}, false, {3});
    QCOMPARE(groups.hidden.value(3).size(), 2);
  }

  void reusedLink()
  {
    const QString link = "https://example.com/sale";
    const auto make = [&](int id, int feedId, const QString &title) {
      Article a = article(id, link, QStringLiteral("2026-12-30T10:00:0%1").arg(id), true, false, title);
      a.feedId = feedId;
      return a;
    };
    // 同じフィードで題名が違えば、題名も同じものだけをまとめる
    auto groups = groupAll({make(1, 1, "sale 1"), make(2, 1, "sale 2"), make(3, 1, "Sale 1!"), make(4, 2, "sale 2"),
                            make(5, 3, "sale 3")});
    QCOMPARE(groups.representative.size(), 2);
    QCOMPARE(groups.representative.value(3), 1);
    QCOMPARE(groups.representative.value(4), 2);
    // フィードごとに題名が1つなら、題名の違いは問わない
    groups = groupAll({make(1, 1, "title"), make(2, 1, "title"), make(3, 2, "title - site")});
    QCOMPARE(groups.hidden.value(1).size(), 2);
  }

  void titles()
  {
    const QString title = QStringLiteral("【速報】新しい製品を発表しました！");
    const auto at = [&](int id, const QString &time, const QString &t) {
      return article(id, QStringLiteral("https://example.com/%1").arg(id), time, true, false, t);
    };
    const QVector<Article> articles{at(1, "2026-12-01T00:00:00", title),
                                    at(2, "2026-12-03T00:00:00", QStringLiteral("［速報］ 新しい製品を発表しました")),
                                    at(3, "2026-12-05T00:00:00", title),
                                    at(4, "2026-12-01T00:00:00", QStringLiteral("お知らせ")),
                                    at(5, "2026-12-01T01:00:00", QStringLiteral("お知らせ"))};
    QVERIFY(groupAll(articles).hidden.isEmpty());
    const auto groups = groupAll(articles, true);
    QCOMPARE(groups.representative.size(), 1);
    QCOMPARE(groups.representative.value(2), 1);
  }

  void loadsWithinFilter()
  {
    insert(1, 1, "https://a.example/1", 0);
    insert(2, 1, "https://a.example/1?utm_source=x", 0);
    insert(3, 2, "https://a.example/1", 0);
    insert(4, 1, "https://a.example/blog", 0); // フィードのホームページ
    insert(5, 1, "https://a.example/blog", 0);
    DuplicateNews::Groups groups;
    QVERIFY(DuplicateNews::load(db_, "feedId=1", false, {}, 0, groups));
    QCOMPARE(groups.representative.size(), 1);
    QCOMPARE(groups.representative.value(2), 1);
    QVERIFY(DuplicateNews::load(db_, QString(), false, {}, 0, groups));
    QCOMPARE(groups.hidden.value(1).size(), 2);
  }

  void alreadyRead()
  {
    insert(1, 2, "http://a.example/1?utm_source=x&id=7", 2);
    insert(2, 1, "https://a.example/2", 0);
    insert(3, 1, "https://a.example/3", 2, 1);
    insert(4, 1, "https://a.example/blog", 2);
    const auto read = [this](const QString &link, const QString &title = QStringLiteral("t")) {
      QSqlQuery q(db_);
      return DuplicateNews::isAlreadyRead(q, article(0, link, {}, true, false, title), "https://a.example/feed", "https://a.example/blog");
    };
    QVERIFY(read("https://a.example/1?id=7"));
    QVERIFY(!read("https://a.example/1?id=8"));
    QVERIFY(!read("https://a.example/1"));
    QVERIFY(!read("https://a.example/2"));
    QVERIFY(read("https://a.example/3")); // 削除済みも、読んだ記事として扱う
    QVERIFY(!read("https://a.example/blog"));
    // 同じフィードの別の題名は新しい記事。別のフィードの題名の違いは問わない
    insert(5, 1, "https://a.example/sale", 2, 0, "sale 1");
    QVERIFY(read("https://a.example/sale", "Sale 1!"));
    QVERIFY(!read("https://a.example/sale", "sale 2"));
    QVERIFY(read("https://a.example/1?id=7", "other title"));
    // 完全に削除した記事のreadは空文字になる
    QSqlQuery q(db_);
    QVERIFY(q.exec("UPDATE news SET read='', deleted=2 WHERE id=3"));
    QVERIFY(!read("https://a.example/3"));
  }

  void marksOnlyScope()
  {
    insert(1, 1, "https://a.example/1", 2);
    insert(2, 1, "https://a.example/1#more", 0);
    insert(3, 2, "https://a.example/1", 0);
    insert(4, 1, "https://a.example/10", 0);
    insert(5, 1, "https://a.example/sale", 2, 0, "sale 1");
    insert(6, 1, "https://a.example/sale", 0, 0, "sale 2");
    QSqlQuery q(db_);
    QVERIFY(DuplicateNews::markSameRead(q, 5, "feedId=1"));
    QCOMPARE(readState(6), 0);
    QVERIFY(DuplicateNews::markSameRead(q, 1, "feedId=1"));
    QCOMPARE(readState(2), 2);
    QCOMPARE(readState(3), 0);
    QCOMPARE(readState(4), 0);
  }

  void tenThousandArticles()
  {
    QVERIFY(db_.transaction());
    for (int i = 1; i <= 10000; ++i)
      insert(i, 1, QStringLiteral("https://a.example/archives/%1.html").arg(i % 9000), 0);
    QVERIFY(db_.commit());
    DuplicateNews::Groups groups;
    QElapsedTimer timer;
    timer.start();
    QVERIFY(DuplicateNews::load(db_, "feedId=1", false, {}, 0, groups));
    qInfo() << "load:" << timer.elapsed() << "ms";
    QCOMPARE(groups.representative.size(), 1000);
    QVERIFY(timer.elapsed() < 2000);
  }
};

QTEST_GUILESS_MAIN(DuplicatesTest)
#include "test_duplicates.moc"
