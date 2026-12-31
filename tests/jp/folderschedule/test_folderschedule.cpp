// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/feedschedule/folderschedule.h"

#include <QSqlQuery>
#include <QtTest>

class FolderScheduleTest : public QObject
{
  Q_OBJECT

  QSqlDatabase db_;

  QString value(int id) const
  {
    QSqlQuery q(db_);
    q.exec(QStringLiteral("SELECT coalesce(updateIntervalEnable, 'null') || ',' || coalesce(updateInterval, 'null') || "
                          "',' || coalesce(updateIntervalType, 'null') FROM feeds WHERE id=%1").arg(id));
    return q.next() ? q.value(0).toString() : QString();
  }
  FolderSchedule::Summary read(int folder)
  {
    FolderSchedule::Summary summary;
    QString error;
    [&] { QVERIFY2(FolderSchedule::read(db_, folder, summary, error), qPrintable(error)); }();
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
    QVERIFY(q.exec("CREATE TABLE feeds(id integer primary key, parentId int, xmlUrl varchar, updateIntervalEnable int, "
                   "updateInterval int, updateIntervalType varchar)"));
    QVERIFY(q.exec("INSERT INTO feeds VALUES (1,0,'',1,5,0),(2,1,NULL,NULL,NULL,NULL),(3,0,'',NULL,NULL,NULL),"
                   "(10,1,'http://a',NULL,NULL,NULL),(11,2,'http://b',-1,30,0),(12,2,'http://c',-1,1,1),"
                   "(20,0,'http://d',1,10,0)"));
  }

  void globalValuesAreEqual()
  {
    // 未設定と「全体の設定を使う」は同じ。残っている間隔の値は比べない
    const auto summary = read(1);
    QCOMPARE(summary.feeds.size(), 3);
    QVERIFY(summary.common.has_value());
    QCOMPARE(summary.common->mode, -1);
  }
  void mixedAndEmpty()
  {
    QSqlQuery q(db_);
    QVERIFY(q.exec("UPDATE feeds SET updateIntervalEnable=1 WHERE id IN (11,12)"));
    QVERIFY(!read(1).common.has_value());
    QVERIFY(!read(2).common.has_value()); // 30分と1時間
    QVERIFY(read(3).feeds.isEmpty());
  }
  void writesOnlyFeedsInside()
  {
    QSqlQuery q(db_);
    QVERIFY(FolderSchedule::write(q, 1, {1, 45, 0}));
    for (int id : {10, 11, 12}) QCOMPARE(value(id), QString("1,45,0"));
    QCOMPARE(value(1), QString("1,5,0"));
    QCOMPARE(value(2), QString("null,null,null"));
    QCOMPARE(value(20), QString("1,10,0"));
    const auto summary = read(1);
    QVERIFY(summary.common.has_value());
    QVERIFY(FolderSchedule::same(*summary.common, {1, 45, 0}));
    QVERIFY(!FolderSchedule::same(*summary.common, {1, 45, 1}));
  }
};

QTEST_GUILESS_MAIN(FolderScheduleTest)
#include "test_folderschedule.moc"
