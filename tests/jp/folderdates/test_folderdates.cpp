// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/feeddates/folderdates.h"

#include <QSqlQuery>
#include <QtTest>

using FolderDates::Mode;

class FolderDatesTest : public QObject
{
  Q_OBJECT

  QSqlDatabase db_;

  QString value(int id) const
  {
    QSqlQuery q(db_);
    q.exec(QStringLiteral("SELECT coalesce(addSingleNewsAnyDateOn, 'null') || ',' || "
                          "coalesce(avoidedOldSingleNewsDateOn, 'null') || ',' || "
                          "coalesce(avoidedOldSingleNewsDate, 'null') FROM feeds WHERE id=%1").arg(id));
    return q.next() ? q.value(0).toString() : QString();
  }
  FolderDates::Summary read(int folder)
  {
    FolderDates::Summary summary;
    QString error;
    [&] { QVERIFY2(FolderDates::read(db_, folder, summary, error), qPrintable(error)); }();
    return summary;
  }

private slots:
  void initTestCase()
  {
    db_ = QSqlDatabase::addDatabase("QSQLITE");
    db_.setDatabaseName(":memory:");
    QVERIFY(db_.open());
  }
  void init()
  {
    // 1:フォルダ（2:フォルダ（11,12）、10）、3:空のフォルダ、20:フォルダの外
    QSqlQuery q(db_);
    QVERIFY(q.exec("DROP TABLE IF EXISTS feeds"));
    QVERIFY(q.exec("CREATE TABLE feeds(id integer primary key, parentId int, xmlUrl varchar, "
                   "addSingleNewsAnyDateOn int, avoidedOldSingleNewsDateOn int, avoidedOldSingleNewsDate varchar)"));
    QVERIFY(q.exec("INSERT INTO feeds VALUES (1,0,'',1,0,NULL),(2,1,NULL,1,0,NULL),(3,0,'',1,0,NULL),"
                   "(10,1,'http://a',0,0,NULL),(11,2,'http://b',NULL,NULL,'2026-01-01'),(12,2,'http://c',0,0,'2026-02-02'),"
                   "(20,0,'http://d',1,0,'2026-03-03')"));
  }

  void ignoresUnusedDates()
  {
    const auto summary = read(1);
    QCOMPARE(summary.feeds.size(), 3);
    QVERIFY(summary.common.has_value());
    QVERIFY(summary.common->mode == Mode::Global);
  }
  void mixedAndEmpty()
  {
    QSqlQuery q(db_);
    QVERIFY(q.exec("UPDATE feeds SET avoidedOldSingleNewsDateOn=1 WHERE id IN (11,12)"));
    QVERIFY(!read(1).common.has_value());
    QVERIFY(!read(2).common.has_value()); // 日付が違う
    QVERIFY(q.exec("UPDATE feeds SET addSingleNewsAnyDateOn=1 WHERE id IN (11,12)"));
    QVERIFY(read(2).common->mode == Mode::Any); // 「問わない」を優先する
    QVERIFY(read(3).feeds.isEmpty());
  }
  void writesOnlyFeedsInside()
  {
    QSqlQuery q(db_);
    QVERIFY(FolderDates::write(q, 1, {Mode::Cutoff, QDate(2026, 12, 1)}));
    for (int id : {10, 11, 12}) QCOMPARE(value(id), QString("0,1,2026-12-01"));
    QCOMPARE(value(1), QString("1,0,null"));
    QCOMPARE(value(20), QString("1,0,2026-03-03"));
    QVERIFY(FolderDates::same(*read(1).common, {Mode::Cutoff, QDate(2026, 12, 1)}));
    // ほかの設定に変えても、指定した日付は残す
    QVERIFY(FolderDates::write(q, 2, {Mode::Any, {}}));
    QCOMPARE(value(11), QString("1,0,2026-12-01"));
    QCOMPARE(value(10), QString("0,1,2026-12-01"));
    QVERIFY(FolderDates::write(q, 2, {Mode::Global, {}}));
    QCOMPARE(value(12), QString("0,0,2026-12-01"));
  }
};

QTEST_GUILESS_MAIN(FolderDatesTest)
#include "test_folderdates.moc"
