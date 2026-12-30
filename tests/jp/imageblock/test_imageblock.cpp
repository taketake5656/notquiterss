// SPDX-License-Identifier: GPL-3.0-or-later
#include "articles/rendering/articlecontent.h"
#include "jp/imagehosts.h"

#include <QtTest>

class ImageBlockTest : public QObject
{
  Q_OBJECT
private slots:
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
