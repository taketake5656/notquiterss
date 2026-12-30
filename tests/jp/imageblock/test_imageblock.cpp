// SPDX-License-Identifier: GPL-3.0-or-later
#include "articles/rendering/articlecontent.h"
#include "jp/imagehosts.h"

#include <QtTest>

class ImageBlockTest : public QObject
{
  Q_OBJECT
private slots:
  void lazyImages_data()
  {
    QTest::addColumn<QString>("attributes");
    QTest::addColumn<QString>("expected");
    QTest::newRow("placeholder") << "src='https://p.example/loading.svg' data-src='https://i.example/a.png'" << "https://i.example/a.png";
    QTest::newRow("inline placeholder") << "src='data:image/gif;base64,R0lGODlh' data-src='/a.png'" << "https://site.example/a.png";
    QTest::newRow("no src") << "data-src='https://i.example/a.png'" << "https://i.example/a.png";
    QTest::newRow("no data-src") << "src='https://i.example/b.png'" << "https://i.example/b.png";
    QTest::newRow("empty data-src") << "src='https://i.example/b.png' data-src=''" << "https://i.example/b.png";
    QTest::newRow("unsafe data-src") << "src='https://i.example/b.png' data-src='javascript:x()'" << "https://i.example/b.png";
    QTest::newRow("local data-src") << "src='https://i.example/b.png' data-src='file:///C:/a.png'" << "https://i.example/b.png";
  }

  void lazyImages()
  {
    QFETCH(QString, attributes);
    QFETCH(QString, expected);
    QSet<QUrl> images;
    const QString html = ArticleContent::sanitize("<img " + attributes + ">", QUrl("https://site.example/post"),
                                                  "p-", true, &images);
    QCOMPARE(images, QSet<QUrl>({QUrl(expected)}));
    QVERIFY(html.contains("src=\"" + expected + "\""));
  }

  void parse()
  {
    const QString text = QStringLiteral(
        " Ads.Example.com \r\n\n*.tracker.example\nhttps://cdn.example.net/banner.png?a=1\n"
        "//img.example.org/x\nads.example.com\ncom\n\nbad host.example\n");
    QCOMPARE(ImageHosts::parse(text),
             QStringList({"ads.example.com", "tracker.example", "cdn.example.net", "img.example.org"}));
    QVERIFY(ImageHosts::parse(QString()).isEmpty());
  }

  void matches_data()
  {
    QTest::addColumn<QString>("url");
    QTest::addColumn<bool>("blocked");
    QTest::newRow("same") << "https://a8.example/x.gif" << true;
    QTest::newRow("subdomain") << "http://ad.jp.a8.example/x.gif" << true;
    QTest::newRow("case and dot") << "http://WWW.A8.Example./x.gif" << true;
    QTest::newRow("similar name") << "https://nota8.example/x.gif" << false;
    QTest::newRow("parent") << "https://example/x.gif" << false;
    QTest::newRow("prefix") << "https://a8.example.org/x.gif" << false;
    QTest::newRow("in the path") << "https://example.org/a8.example/x.gif" << false;
    QTest::newRow("inline") << "data:image/png;base64,AAAA" << false;
  }

  void matches()
  {
    QFETCH(QString, url);
    QFETCH(bool, blocked);
    QCOMPARE(ImageHosts::matches(QUrl(url), {"a8.example"}), blocked);
  }

  void articleImages()
  {
    const QString html = QStringLiteral(
        "<p>Text<img src='//ad.example/pixel.gif' alt='Ad label'>"
        "<img src='/photo.jpg'></p>");
    QSet<QUrl> images;
    const QString result = ArticleContent::sanitize(
        html, QUrl("https://site.example/post"), QString(), true, &images,
        [](const QUrl &url) { return ImageHosts::matches(url, {"ad.example"}); });
    QCOMPARE(images, QSet<QUrl>({QUrl("https://site.example/photo.jpg")}));
    QVERIFY(result.contains("Text"));
    QVERIFY(result.contains("photo.jpg"));
    QVERIFY(!result.contains("ad.example"));
    QVERIFY(!result.contains("Ad label"));
  }
};

QTEST_GUILESS_MAIN(ImageBlockTest)
#include "test_imageblock.moc"
