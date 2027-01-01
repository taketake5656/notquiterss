#include "jp/pinnedheader.h"

#include <QAbstractTextDocumentLayout>
#include <QContextMenuEvent>
#include <QFile>
#include <QScrollBar>
#include <QSignalSpy>
#include <QTextBrowser>
#include <QTextFrame>
#include <QWheelEvent>
#include <QtTest>

class TestPinnedHeader : public QObject
{
  Q_OBJECT
private slots:
  void init();
  void cleanup() { delete view_; view_ = nullptr; }
  void showsOnlyWhenScrolled();
  void looksLikeTheTop();
  void inactiveForNewspaper();
  void tallHeaderIsNotPinned();
  void pageStepSkipsNoLines();
  void anchorIsNotCovered();
  void foundTextIsNotCovered();
  void linkIsClickable();
  void dragSelectsTitle();
  void contextMenuPointsToHeader();
  void wheelScrolls();
  void followsResize();

private:
  void load(const QString &title);
  int value() const { return view_->verticalScrollBar()->value(); }
  void scrollTo(int v) { view_->verticalScrollBar()->setValue(v); }
  QPoint linkPoint() const;
  QTextBrowser *view_ = nullptr;
  PinnedHeader *header_ = nullptr;
};

void TestPinnedHeader::load(const QString &title)
{
  QFile file(TEMPLATE_DIR "/news.html");
  QVERIFY(file.open(QFile::ReadOnly));
  QString body;
  for (int i = 0; i < 200; ++i)
    body += i == 120 ? QStringLiteral("<p><a name=\"target\">needle</a></p>") : QStringLiteral("<p>line %1</p>").arg(i);
  view_->setHtml(QString::fromUtf8(file.readAll())
      .arg("body { margin: 0; background: #ffffff; } .titleTable { background: #ddeeff; }", "<a href=\"https://example.com/a\">" + title + "</a>",
           "2027/01/02 12:00", "Author: test", body, "#808080"));
}

void TestPinnedHeader::init()
{
  view_ = new QTextBrowser;
  view_->setOpenLinks(false);
  view_->resize(500, 400);
  header_ = new PinnedHeader(view_);
  load("Title of article");
  header_->setActive(true);
  view_->show();
  QVERIFY(QTest::qWaitForWindowExposed(view_));
  QCoreApplication::processEvents();
  QVERIFY(header_->pinnedHeight() > 20);
}

QPoint TestPinnedHeader::linkPoint() const
{
  for (int y = 0; y < header_->height(); ++y)
    for (int x = 0; x < 100; ++x)
      if (!view_->document()->documentLayout()->anchorAt(QPointF(x, y)).isEmpty()) return QPoint(x + 5, y + 5);
  return QPoint();
}

void TestPinnedHeader::showsOnlyWhenScrolled()
{
  QVERIFY(header_->isHidden());
  scrollTo(1);
  QVERIFY(header_->isVisible());
  QCOMPARE(header_->geometry().topLeft(), view_->viewport()->geometry().topLeft());
  QCOMPARE(header_->width(), view_->viewport()->width());
  QCOMPARE(header_->height(), header_->pinnedHeight());
  scrollTo(0);
  QVERIFY(header_->isHidden());
  scrollTo(500);
  view_->clear();
  QVERIFY(header_->isHidden());
}

void TestPinnedHeader::looksLikeTheTop()
{
  const int height = header_->pinnedHeight();
  const QImage top = view_->viewport()->grab(QRect(0, 0, view_->viewport()->width(), height)).toImage();
  scrollTo(700);
  const QImage pinned = header_->grab().toImage();
  QCOMPARE(pinned.convertToFormat(QImage::Format_RGB32), top.convertToFormat(QImage::Format_RGB32));
  // 下端の近くに区切り線があり、本文は入らない
  QList<int> lines;
  for (int y = 0; y < height; ++y)
    if (pinned.pixelColor(pinned.width() / 2, y).lightness() < 128
        && pinned.pixelColor(pinned.width() - 20, y).lightness() < 128) lines.append(y);
  QCOMPARE(lines.size(), 1);
  QVERIFY(lines.first() > height / 2);
  QVERIFY(view_->cursorRect(view_->document()->find("line 0")).top() + value() >= height);
}

void TestPinnedHeader::inactiveForNewspaper()
{
  scrollTo(500);
  header_->setActive(false);
  QVERIFY(header_->isHidden());
  QCOMPARE(header_->pinnedHeight(), 0);
}

void TestPinnedHeader::tallHeaderIsNotPinned()
{
  load(QString("long title ").repeated(150));
  scrollTo(500);
  QVERIFY(header_->isHidden());
}

void TestPinnedHeader::pageStepSkipsNoLines()
{
  const int step = view_->viewport()->height() - header_->pinnedHeight();
  QTest::keyClick(view_, Qt::Key_PageDown);
  QCOMPARE(value(), step);
  QTest::keyClick(view_, Qt::Key_PageDown);
  QCOMPARE(value(), 2 * step);
  QTest::keyClick(view_, Qt::Key_PageUp);
  QCOMPARE(value(), step);
}

void TestPinnedHeader::anchorIsNotCovered()
{
  header_->scrollToAnchor("target");
  const QTextCursor found = view_->document()->find("needle");
  const int top = view_->cursorRect(found).top();
  QVERIFY2(top >= header_->height() - 1 && top < view_->viewport()->height(), qPrintable(QString::number(top)));
}

void TestPinnedHeader::foundTextIsNotCovered()
{
  scrollTo(view_->verticalScrollBar()->maximum());
  view_->setTextCursor(view_->document()->find("needle"));
  view_->ensureCursorVisible();
  header_->revealCursor();
  QVERIFY(view_->cursorRect().top() >= header_->height());
  QVERIFY(view_->cursorRect().bottom() < view_->viewport()->height());
}

void TestPinnedHeader::linkIsClickable()
{
  scrollTo(700);
  QSignalSpy clicked(header_, &PinnedHeader::linkClicked);
  const QPoint point = linkPoint();
  QVERIFY(!point.isNull());
  QTest::mouseClick(header_, Qt::LeftButton, {}, point);
  QCOMPARE(clicked.size(), 1);
  QCOMPARE(clicked.first().first().toUrl(), QUrl("https://example.com/a"));
  QTest::mouseClick(header_, Qt::LeftButton, {}, QPoint(header_->width() / 2, header_->height() - 2));
  QCOMPARE(clicked.size(), 1);
  QCOMPARE(value(), 700);
}

void TestPinnedHeader::dragSelectsTitle()
{
  scrollTo(700);
  QSignalSpy clicked(header_, &PinnedHeader::linkClicked);
  const QPoint from = linkPoint();
  const QPoint to = from + QPoint(60, 0);
  QTest::mousePress(header_, Qt::LeftButton, {}, from);
  QMouseEvent move(QEvent::MouseMove, QPointF(to), header_->mapToGlobal(QPointF(to)),
                   Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
  QCoreApplication::sendEvent(header_, &move);
  QTest::mouseRelease(header_, Qt::LeftButton, {}, to);
  QVERIFY(QString("Title of article").contains(view_->textCursor().selectedText()));
  QVERIFY(view_->textCursor().selectedText().size() > 2);
  QCOMPARE(clicked.size(), 0);
  QCOMPARE(value(), 700);
}

void TestPinnedHeader::contextMenuPointsToHeader()
{
  scrollTo(700);
  const QPoint point = linkPoint();
  const QPoint global = header_->mapToGlobal(point);
  QString anchor;
  QPoint menu;
  connect(header_, &PinnedHeader::contextMenuRequested, this, [&](const QPoint &p) {
    anchor = view_->anchorAt(p);
    menu = header_->menuPosition(p);
  });
  QContextMenuEvent event(QContextMenuEvent::Mouse, point, global);
  QCoreApplication::sendEvent(header_, &event);
  QCOMPARE(anchor, QString("https://example.com/a"));
  QCOMPARE(menu, global);
  QCOMPARE(header_->menuPosition(QPoint(3, 4)), view_->viewport()->mapToGlobal(QPoint(3, 4)));
}

void TestPinnedHeader::wheelScrolls()
{
  scrollTo(700);
  const QPointF point(10, 10);
  QWheelEvent event(point, header_->mapToGlobal(point), QPoint(), QPoint(0, -120),
                    Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
  QCoreApplication::sendEvent(header_, &event);
  QVERIFY(value() > 700);
}

void TestPinnedHeader::followsResize()
{
  scrollTo(700);
  view_->resize(380, 420);
  QTRY_COMPARE(header_->width(), view_->viewport()->width());
  QCOMPARE(header_->height(), header_->pinnedHeight());
  view_->resize(380, 90);
  QTRY_VERIFY(header_->isHidden());
}

QTEST_MAIN(TestPinnedHeader)
#include "test_pinnedheader.moc"
