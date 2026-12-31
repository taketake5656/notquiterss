// SPDX-License-Identifier: GPL-3.0-or-later
#include "articles/rendering/articlecontent.h"
#include "jp/articlestyle.h"

#include <QtTest>

class ArticleStyleTest : public QObject
{
  Q_OBJECT

  static QString render(const QString &html, bool dark = false)
  {
    ArticleStyle style(dark ? Qt::white : Qt::black, dark ? QColor("#202020") : QColor(Qt::white));
    QSet<QUrl> images;
    return ArticleContent::sanitize(html, QUrl("https://site.example/"), "p-", true, &images, nullptr, &style);
  }

private slots:
  void box()
  {
    const QString html = render("<div style=\"border-style: solid ; border-width: 1px; padding: 10px 15px 10px 20px; "
                                "border-color: #87cefa; color: #800080; background-color:#f0f8ff;\">text</div>after");
    for (const char *part : {"<table", "background-color:#f0f8ff;", "border-top:1px solid #87cefa;",
                             "border-left:1px solid #87cefa;", "padding-top:10px;", "padding-right:15px;",
                             "padding-bottom:10px;", "padding-left:20px;", "color:#800080;"})
      QVERIFY2(html.contains(part), part);
    QVERIFY(html.indexOf("</table>") < html.indexOf("after"));
  }

  void css_data()
  {
    QTest::addColumn<QString>("html");
    QTest::addColumn<bool>("dark");
    QTest::addColumn<QString>("contained");
    QTest::addColumn<QString>("missing");
    const QString span = "<span style=\"%1\">x</span>";
    QTest::newRow("color") << span.arg("color: Green !important") << false << "color:#008000;" << "";
    QTest::newRow("rgb") << span.arg("color:rgb(255, 0, 0)") << false << "color:#ff0000;" << "";
    QTest::newRow("rgba") << span.arg("color:rgba(0,0,0,.5)") << false << "color:#808080;" << "";
    QTest::newRow("transparent") << span.arg("background-color:transparent") << false << "x" << "background";
    QTest::newRow("font") << "<font color=\"#0000ff\">x</font>" << false << "color:#0000ff;" << "font";
    QTest::newRow("cell") << "<table><tr><td bgcolor=\"#ffff00\">x</td></tr></table>" << false << "background-color:#ffff00;" << "";
    QTest::newRow("shorthand") << "<div style=\"background:#eee url(x.png)\">x</div>" << false << "background-color:#eeeeee;" << "url";
    QTest::newRow("one side") << "<div style=\"border-left:solid 4px red\">x</div>" << false << "border-left:4px solid #ff0000;" << "border-top";
    QTest::newRow("no border") << "<div style=\"border:none;padding:5px\">x</div>" << false << "x" << "<table";
    QTest::newRow("same background") << "<div style=\"background:#fff\">x</div>" << false << "x" << "<table";
    QTest::newRow("white on white") << span.arg("color:#fff") << false << "x" << "color:";
    QTest::newRow("black in dark") << span.arg("color:#000") << true << "x" << "color:";
    QTest::newRow("pair in dark") << span.arg("color:#000;background-color:#fff") << true << "background-color:#ffffff;" << "";
    QTest::newRow("background in dark") << "<div style=\"background:#fff\">x</div>" << true << "x" << "background";
    QTest::newRow("nested") << "<div style=\"background:#333;color:#fff\"><b style=\"color:#ff0\">x</b></div>" << false << "color:#ffff00;" << "";
    QTest::newRow("after nested") << "<div style=\"background:#333;color:#fff\">x</div><b style=\"color:#ff0\">y</b>" << false << "<b>y" << "#ffff00";
    QTest::newRow("align") << "<div align=\"center\"><blockquote><p>x</p></blockquote></div>" << false << "<p style=\"text-align:center;\">" << "";
    QTest::newRow("align left inside") << "<center><div style=\"text-align:left\"><p>x</p></div></center>" << false << "<p>x" << "text-align:center";
    QTest::newRow("align and table") << "<center><table><tr><td><p>x</p></td></tr></table></center>" << false << "<p>x" << "text-align";
    QTest::newRow("unsafe") << span.arg("color:expression(alert(1));background:url(javascript:x)") << false << "x" << "(";
    QTest::newRow("figure") << "<h2>x</h2><figure><img src=\"a.png\"><figcaption>y</figcaption></figure>" << false << "</h2><div><img" << "<fig";
    QTest::newRow("figcaption") << "<figure><img src=\"a.png\"><figcaption>y</figcaption></figure>" << false << "<div>y</div></div>" << "<fig";
    QTest::newRow("quote") << "<span style='color:red&quot; onclick=&quot;x'>x</span>" << false << "x" << "onclick";
  }

  void css()
  {
    QFETCH(QString, html);
    QFETCH(bool, dark);
    QFETCH(QString, contained);
    QFETCH(QString, missing);
    const QString result = render(html, dark);
    QVERIFY2(result.contains(contained), qPrintable(result));
    if (!missing.isEmpty()) QVERIFY2(!result.contains(missing), qPrintable(result));
  }

  void deepNesting()
  {
    const QString open = "<div style=\"border:1px solid red\">";
    QCOMPARE(render(open.repeated(20) + "x").count("<table"), 6);
  }
};
QTEST_GUILESS_MAIN(ArticleStyleTest)
#include "test_articlestyle.moc"
