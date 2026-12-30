// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/fulltext/articleextractor.h"
#include "jp/fulltext/fulltextstore.h"

#include <QSqlError>
#include <QtTest>

namespace {
const QString Sentence = QStringLiteral("これは本文の段落です。部品の交換手順と、使ってみた感想を順番に説明します。");

QString paragraphs(int count)
{
  QString result;
  for (int i = 1; i <= count; ++i) result += QStringLiteral("<p>第%1段落。%2</p>").arg(i).arg(Sentence);
  return result;
}

QString extract(const QString &body, const QString &xpath = {}, const QString &title = QStringLiteral("題名"),
                const QString &head = {})
{
  return ArticleExtractor::extract(QStringLiteral("<!DOCTYPE html><html><head>%1</head><body>%2</body></html>")
                                       .arg(head, body),
                                   {QUrl("https://site.example/dir/page.html"), title, xpath});
}
}

class FullTextTest : public QObject
{
  Q_OBJECT

private slots:
  void knownBody()
  {
    const QString html = extract(
        "<header><a href='/'>サイト名</a></header><nav><ul><li><a href='/a'>メニュー項目</a></li></ul></nav>"
        "<article class='post category-car tag-parts'><h1>題名</h1><div class='entry-content'>" + paragraphs(6) +
        "<div class='sns-share-buttons'><a href='/s'>共有する</a></div>"
        "<div class='adsbygoogle'>広告の文</div><img src='../img/a.jpg' class='x' onclick='y()'>"
        "</div><div class='related-posts'><a href='/r'>関連記事</a></div></article>"
        "<aside>サイドバーの文</aside><footer>著作権表示</footer><script>alert(1)</script>");
    QVERIFY(html.contains("第1段落") && html.contains("第6段落"));
    for (const char *unwanted : {"サイト名", "メニュー項目", "共有する", "広告の文", "関連記事", "サイドバー", "著作権",
                                 "alert", "onclick", "題名"})
      QVERIFY2(!html.contains(QString::fromUtf8(unwanted)), unwanted);
    QVERIFY(html.contains("https://site.example/img/a.jpg"));
  }

  void bodyInsideWidget()
  {
    // Bloggerは、記事全体をwidgetという名前の部品に入れる
    const QString html = extract("<div class='widget Blog'><div class='post-body' itemprop='articleBody'>" +
                                 paragraphs(3) + "</div></div><div class='widget'>" +
                                 QString("<a href='/x'>人気の記事</a>").repeated(40) + "</div>");
    QVERIFY(html.contains("第3段落"));
    QVERIFY(!html.contains("人気の記事"));
  }

  void withoutKnownNames()
  {
    QString html = extract("<div id='x1'><div>" + QString("<a href='/m'>記事への長いリンクの題名</a>").repeated(30) +
                           "</div><div id='x2'>" + paragraphs(5) + "</div></div>");
    QVERIFY(html.contains("第5段落"));
    QVERIFY(!html.contains("長いリンク"));
    // 段落を使わず、brだけで改行する記事
    html = extract("<div id='x1'><div id='x2'>" + (Sentence + "<br>").repeated(5) + "</div></div>");
    QVERIFY(html.contains(Sentence));
  }

  void notFound()
  {
    QVERIFY(extract("<div>短い文</div>").isEmpty());
    QVERIFY(extract("<ul>" + QString("<li><a href='/a'>一覧の項目の題名</a></li>").repeated(50) + "</ul>").isEmpty());
    QVERIFY(ArticleExtractor::extract({}, {}).isEmpty());
  }

  void xpath()
  {
    const QString body = "<div class='entry-content'>" + paragraphs(6) + "</div><div id='memo'><p>選んだ場所</p></div>";
    QVERIFY(extract(body, "//div[@id='memo']").contains("選んだ場所"));
    QVERIFY(!extract(body, "//div[@id='memo']").contains("第1段落"));
    // 誤った式と、一致しない式では自動の判定に戻す
    QVERIFY(extract(body, "//div[").contains("第1段落"));
    QVERIFY(extract(body, "//div[@id='none']").contains("第1段落"));
  }

  void images()
  {
    const QString lead = "<meta property='og:image' content='/lead.jpg'>";
    QVERIFY(extract("<div class='entry-content'>" + paragraphs(6) + "</div>", {}, {}, lead)
                .contains("https://site.example/lead.jpg"));
    const QString html = extract("<div class='entry-content'>" + paragraphs(6) +
                                 "<img src='data:image/gif;base64,AAAA' data-src='/real.jpg'>"
                                 "<img srcset='/small.jpg 1x, /large.jpg 2x'></div>", {}, {}, lead);
    QVERIFY(html.contains("https://site.example/real.jpg"));
    QVERIFY(html.contains("https://site.example/small.jpg"));
    QVERIFY(!html.contains("lead.jpg"));
    // 画像のない記事に、記事ページ自体を画像として付けない
    QVERIFY(!extract("<div class='entry-content'>" + paragraphs(6) + "<img src=''></div>").contains("page.html"));
    QVERIFY(!html.contains("data:image"));
  }

  void anchors()
  {
    const QString html = extract("<div class='entry-content' id='main'><a href='#note1'>注1</a>" + paragraphs(6) +
                                 "<p id='note1'>注の説明</p><p id='unused'>末尾</p></div>");
    QVERIFY(html.contains("href=\"#note1\"") && html.contains("id=\"note1\""));
    QVERIFY(!html.contains("id=\"main\"") && !html.contains("unused"));
  }

  void encodings()
  {
    const QByteArray sjis = QByteArray::fromHex("93fa967b8cea"); // 日本語
    QCOMPARE(ArticleExtractor::decode(sjis, "text/html; charset=Shift_JIS"), QStringLiteral("日本語"));
    QCOMPARE(ArticleExtractor::decode("<meta charset=\"shift_jis\">" + sjis, "text/html").right(3),
             QStringLiteral("日本語"));
    QCOMPARE(ArticleExtractor::decode(QStringLiteral("日本語").toUtf8(), {}), QStringLiteral("日本語"));
  }

  void initTestCase()
  {
    db_ = QSqlDatabase::addDatabase("QSQLITE");
    db_.setDatabaseName(":memory:");
    QVERIFY(db_.open());
    QSqlQuery q(db_);
    for (const char *sql : {
             "CREATE TABLE feeds(id integer primary key, xmlUrl, htmlUrl)",
             "CREATE TABLE news(id integer primary key, feedId, title, link_href, link_alternate, published, "
             "received, new integer, starred integer, deleted integer)",
             "CREATE TABLE feeds_ex(id integer primary key, feedId integer, name varchar, value varchar)",
             "CREATE TABLE news_ex(id integer primary key, feedId integer, newsId integer, name varchar, value varchar)"})
      QVERIFY2(q.exec(sql), qPrintable(q.lastError().text()));
  }

  void init()
  {
    QSqlQuery q(db_);
    for (const char *sql : {
             "DELETE FROM feeds", "DELETE FROM news", "DELETE FROM feeds_ex", "DELETE FROM news_ex",
             "INSERT INTO feeds VALUES (1, 'https://a.example/feed', 'https://a.example/'), (2, 'x', 'y')",
             "INSERT INTO news VALUES "
             "(1, 1, 'one', '/1', '', '2026-01-01T00:00:00', '2026-12-01T00:00:00', 1, 0, 0),"
             "(2, 1, 'two', '', '/2', '2026-12-01T00:00:00', '2026-12-01T00:00:00', 1, 0, 0),"
             "(3, 1, 'three', '/3', '', '2026-01-01T00:00:00', '2026-01-01T00:00:00', 0, 1, 0),"
             "(4, 2, 'four', '/4', '', '', '2026-01-01T00:00:00', 1, 0, 0),"
             "(5, 1, 'five', '/5', '', '2026-01-01T00:00:00', '2026-01-01T00:00:00', 1, 0, 1)",
             "INSERT INTO feeds_ex(feedId, name, value) VALUES (1, 'showNotification', '1')",
             "INSERT INTO news_ex(feedId, newsId, name, value) VALUES (1, 99, 'other', 'kept')"})
      QVERIFY2(q.exec(sql), qPrintable(q.lastError().text()));
  }

  void views()
  {
    using namespace FullTextStore;
    QHash<int, QString> bodies{{1, "feed"}, {2, "feed"}};
    QVERIFY(saveText(db_, 1, "full"));
    QCOMPARE(count("name='jp.fullText'"), 0); // 既定は抜粋なので、保存しない

    QVERIFY(setArticleFull(db_, 1, true));
    QVERIFY(saveText(db_, 1, "full"));
    QVERIFY(articleState(db_, 1).full && articleState(db_, 1).stored);
    apply(db_, bodies);
    QCOMPARE(bodies.value(1), QString("full"));
    QCOMPARE(bodies.value(2), QString("feed"));

    QVERIFY(setFeedsFull(db_, {1}, true));
    QVERIFY(articleState(db_, 2).full && !articleState(db_, 2).stored);
    QVERIFY(!articleState(db_, 4).full);
    // 記事ごとの選択は、フィードの設定より優先する
    QVERIFY(setArticleFull(db_, 1, false));
    bodies = {{1, "feed"}};
    apply(db_, bodies);
    QCOMPARE(bodies.value(1), QString("feed"));
    // フィードの設定と同じ選択は残さない
    QVERIFY(setArticleFull(db_, 1, true));
    QCOMPARE(count("name='jp.bodyView'"), 0);
    QVERIFY(articleState(db_, 1).full);
    QCOMPARE(articleState(db_, 50).feedId, 0);
  }

  void backToExcerpt()
  {
    using namespace FullTextStore;
    const auto fill = [this] {
      QVERIFY(setFeedsFull(db_, {1, 2}, true));
      for (int id = 1; id <= 5; ++id) QVERIFY(saveText(db_, id, "full"));
      QCOMPARE(count("name='jp.fullText'"), 5);
    };
    fill();
    // 記事だけを抜粋に戻す
    QVERIFY(setArticleFull(db_, 1, false));
    QCOMPARE(count("name='jp.fullText'"), 4);
    QCOMPARE(count("name='jp.fullText' AND newsId=1"), 0);
    // フィードを抜粋に戻す。ほかのフィードと、記事ごとに全文を選んだものは残す
    QVERIFY(setFeedsFull(db_, {1}, false));
    QCOMPARE(count("name='jp.fullText'"), 1);
    QVERIFY(setArticleFull(db_, 2, true));
    QVERIFY(saveText(db_, 2, "full"));
    QVERIFY(saveFeedOptions(db_, 2, {}));
    QCOMPARE(count("name='jp.fullText'"), 1);
    QCOMPARE(count("name='jp.fullText' AND newsId=2"), 1);
    QCOMPARE(count("name='other'"), 1);
  }

  void notes()
  {
    QVERIFY(FullTextStore::setFeedsFull(db_, {1}, true));
    QHash<int, QString> bodies{{1, "feed"}};
    FullTextStore::setNote(1, "<reason>");
    FullTextStore::apply(db_, bodies);
    QVERIFY(bodies.value(1).startsWith("feed") && bodies.value(1).contains("&lt;reason&gt;"));
    FullTextStore::setNote(1, {});
    bodies = {{1, "feed"}};
    FullTextStore::apply(db_, bodies);
    QCOMPARE(bodies.value(1), QString("feed"));
  }

  void options()
  {
    using namespace FullTextStore;
    QVERIFY(saveFeedOptions(db_, 1, {true, true, " //main "}));
    FeedOptions saved = feedOptions(db_, 1);
    QVERIFY(saved.full && saved.onUpdate);
    QCOMPARE(saved.xpath, QString("//main"));
    // 一括設定は、取得時期と本文の位置を変えない
    QVERIFY(setFeedsFull(db_, {1, 2}, false));
    saved = feedOptions(db_, 1);
    QVERIFY(!saved.full && saved.onUpdate);
    QCOMPARE(saved.xpath, QString("//main"));
    QVERIFY(saveFeedOptions(db_, 1, {}));
    QSqlQuery q(db_);
    QVERIFY(q.exec("SELECT group_concat(name) FROM feeds_ex") && q.next());
    QCOMPARE(q.value(0).toString(), QString("showNotification"));
  }

  void updates()
  {
    using namespace FullTextStore;
    QVERIFY(setFeedsFull(db_, {1}, true));
    QVERIFY(missingTexts(db_, 1, 10).isEmpty()); // 既定は、記事を開いたとき
    QVERIFY(saveFeedOptions(db_, 1, {true, true, {}}));
    auto articles = missingTexts(db_, 1, 10);
    QCOMPARE(articles.size(), 2);
    QCOMPARE(articles.at(0).link, QString("/2"));
    QCOMPARE(articles.at(1).title, QString("one"));
    QCOMPARE(missingTexts(db_, 1, 1).size(), 1);
    QVERIFY(saveText(db_, 1, "full"));
    QCOMPARE(missingTexts(db_, 1, 10).size(), 1);
    QCOMPARE(feedSource(db_, 1).feedUrl, QUrl("https://a.example/feed"));
  }

  void removal()
  {
    using namespace FullTextStore;
    QVERIFY(setFeedsFull(db_, {1, 2}, true));
    for (int id = 1; id <= 5; ++id) QVERIFY(saveText(db_, id, "full"));
    QSqlQuery q(db_);
    QVERIFY(q.exec("INSERT INTO news_ex(feedId, newsId, name, value) VALUES (1, 5, 'jp.bodyView', 'full')"));
    int removed = 0;
    QVERIFY(removeOld(q, {"1"}, QDateTime::fromString("2026-06-01T00:00:00Z", Qt::ISODate), removed));
    QCOMPARE(removed, 2); // 1と5。3はスター付き、4は別のフィード
    QCOMPARE(count("name='jp.fullText'"), 3);
    QVERIFY(removeOld(q, {"1", "2"}, QDateTime::fromString("2026-06-01T00:00:00Z", Qt::ISODate), removed));
    QCOMPARE(removed, 1); // 公開日時のない4は、受信日時で比べる

    // 「削除済み」にある間は残し、完全に消したら一緒に消す
    QVERIFY(saveText(db_, 5, "full"));
    QVERIFY(removeOrphans(q));
    QCOMPARE(count("newsId=5"), 2);
    QVERIFY(q.exec("UPDATE news SET deleted=2 WHERE id=5"));
    QVERIFY(q.exec("DELETE FROM news WHERE id=3"));
    QVERIFY(removeOrphans(q));
    QCOMPARE(count("newsId IN (3, 5)"), 0);
    QCOMPARE(count("newsId=2"), 1);
    QCOMPARE(count("name='other'"), 1);
    QVERIFY(saveText(db_, 5, "late")); // 取得中に削除された
    QCOMPARE(count("newsId=5"), 0);
  }

private:
  int count(const QString &where)
  {
    QSqlQuery q(db_);
    return q.exec("SELECT count(*) FROM news_ex WHERE " + where) && q.next() ? q.value(0).toInt() : -1;
  }

  QSqlDatabase db_;
};

QTEST_GUILESS_MAIN(FullTextTest)
#include "test_fulltext.moc"
