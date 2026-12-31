// SPDX-License-Identifier: GPL-3.0-or-later
#include "feeds/feedhealth.h"
#include "jp/webview/verificationmark.h"

#include <QStandardItemModel>
#include <QTreeView>
#include <QtTest>

class VerificationMarkTest : public QObject
{
  Q_OBJECT

  QStandardItemModel model_;
  QTreeView view_;
  QList<int> opened_;

  QPoint mark(int row) const
  {
    const QRect rect = view_.visualRect(model_.index(row, 0));
    return VerificationMark::markRect(rect, view_.fontMetrics().height(), view_.isRightToLeft()).center();
  }

private slots:
  void initTestCase()
  {
    // 0行目だけ認証待ち
    for (int i = 0; i < 3; ++i) model_.appendRow(new QStandardItem(QStringLiteral("feed %1").arg(i)));
    view_.setModel(&model_);
    view_.setHeaderHidden(true);
    view_.resize(300, 200);
    new VerificationMark(&view_, [](const QModelIndex &index) { return index.row() == 0; },
                         [this](const QModelIndex &index) { opened_.append(index.row()); });
    view_.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view_));
  }
  void init()
  {
    opened_.clear();
    view_.setLayoutDirection(Qt::LeftToRight);
    view_.selectionModel()->clear();
  }

  void clickOpensWithoutSelecting()
  {
    QTest::mouseClick(view_.viewport(), Qt::LeftButton, {}, mark(0));
    QCOMPARE(opened_, QList<int>{0});
    QVERIFY(!view_.selectionModel()->hasSelection());
  }
  void otherPlacesKeepNormalClick()
  {
    QTest::mouseClick(view_.viewport(), Qt::LeftButton, {}, mark(1));
    QVERIFY(view_.selectionModel()->isSelected(model_.index(1, 0)));
    const QRect row = view_.visualRect(model_.index(0, 0));
    QTest::mouseClick(view_.viewport(), Qt::LeftButton, {}, row.center());
    QVERIFY(view_.selectionModel()->isSelected(model_.index(0, 0)));
    QTest::mouseClick(view_.viewport(), Qt::RightButton, {}, mark(0));
    QVERIFY(opened_.isEmpty());
  }
  void releaseElsewhereCancels()
  {
    QTest::mousePress(view_.viewport(), Qt::LeftButton, {}, mark(0));
    QTest::mouseRelease(view_.viewport(), Qt::LeftButton, {}, mark(1));
    QVERIFY(opened_.isEmpty());
    QTest::mouseClick(view_.viewport(), Qt::LeftButton, {}, mark(0));
    QCOMPARE(opened_, QList<int>{0});
  }
  void rightToLeft()
  {
    view_.setLayoutDirection(Qt::RightToLeft);
    QVERIFY(mark(0).x() < view_.viewport()->width() / 2);
    QTest::mouseClick(view_.viewport(), Qt::LeftButton, {}, mark(0));
    QCOMPARE(opened_, QList<int>{0});
  }

  void waitingStatus()
  {
    // 自動更新の1回目でも警告を出し、中止では変えない
    QString status = FeedHealth::finish("0", "-8 verification required", false);
    QVERIFY(FeedHealth::read(status).warning);
    QVERIFY(FeedHealth::read(status).verification);
    QCOMPARE(FeedHealth::finish(status, "cancelled", false), status);
    // 別の失敗に変わったら、認証待ちではない
    const QString failed = FeedHealth::finish(status, "-1 HTTP 502", false);
    QVERIFY(FeedHealth::read(failed).warning);
    QVERIFY(!FeedHealth::read(failed).verification);
    status = FeedHealth::finish(status, "0", false);
    QVERIFY(!FeedHealth::read(status).warning);
    QVERIFY(!FeedHealth::read(status).verification);
    QVERIFY(!FeedHealth::read(FeedHealth::finish("0", "-80 other", false)).verification);
  }
};

QTEST_MAIN(VerificationMarkTest)
#include "test_verificationmark.moc"
