// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/feedsort/feedorder.h"

#include <QLocale>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QtTest>

class FeedSortTest : public QObject
{
  Q_OBJECT
  QSqlDatabase db;

  void add(int id, int parent, int row, const QString &name, const QString &url)
  {
    QSqlQuery q(db);
    QVERIFY(q.prepare("INSERT INTO feeds VALUES(?,?,?,?,?)"));
    for (const QVariant &value : {QVariant(id), QVariant(parent), QVariant(row), QVariant(name), QVariant(url)})
      q.addBindValue(value);
    QVERIFY2(q.exec(), qPrintable(q.lastError().text()));
  }

  QString order(int parent)
  {
    QSqlQuery q(db);
    QStringList ids;
    if (!q.exec(QString("SELECT id, rowToParent FROM feeds WHERE parentId=%1 ORDER BY rowToParent").arg(parent)))
      return "failed";
    while (q.next()) {
      if (q.value(1).toInt() != ids.size()) return "gap";
      ids.append(q.value(0).toString());
    }
    return ids.join(',');
  }

private slots:
  void initTestCase() { QLocale::setDefault(QLocale(QLocale::Japanese, QLocale::Japan)); }

  void init()
  {
    db = QSqlDatabase::addDatabase("QSQLITE", "feed-sort-test");
    db.setDatabaseName(":memory:");
    QVERIFY(db.open());
    QSqlQuery q(db);
    QVERIFY(q.exec("CREATE TABLE feeds(id INTEGER PRIMARY KEY, parentId, rowToParent, text, xmlUrl)"));
  }

  void cleanup()
  {
    db.close();
    db = QSqlDatabase();
    QSqlDatabase::removeDatabase("feed-sort-test");
  }

  // 大文字と小文字、前後の空白を区別せず、数字は大きさで比べる
  void names()
  {
    add(1, 0, 0, "Site 10", "u");
    add(2, 0, 1, "banana", "u");
    add(3, 0, 2, "Site 2", "u");
    add(4, 0, 3, QString::fromUtf8("いぬ"), "u");
    add(5, 0, 4, "Apple", "u");
    add(6, 0, 5, QString::fromUtf8("アリ"), "u");
    add(7, 0, 6, "  cherry", "u");
    bool changed = false;
    QString error;
    QVERIFY2(FeedOrder::sortByName(db, 0, changed, error), qPrintable(error));
    QVERIFY(changed);
    QCOMPARE(order(0), QString("5,2,7,3,1,6,4"));
  }

  // フォルダを先頭にまとめ、選んだフォルダの直下だけを変える
  void foldersFirst()
  {
    add(1, 0, 0, "z", "u");
    add(2, 0, 1, "folder", "");
    add(3, 2, 0, "c", "u");
    add(4, 2, 1, "sub b", {});
    add(5, 2, 2, "a", "u");
    add(6, 2, 3, "sub a", "");
    add(7, 4, 0, "y", "u");
    add(8, 4, 1, "x", "u");
    bool changed = false;
    QString error;
    QVERIFY2(FeedOrder::sortByName(db, 2, changed, error), qPrintable(error));
    QVERIFY(changed);
    QCOMPARE(order(2), QString("6,4,5,3"));
    QCOMPARE(order(4), QString("7,8"));
    QCOMPARE(order(0), QString("1,2"));
  }

  // 同じ名前は今の順番を保つ。並び終えていれば何も変えない
  void unchanged()
  {
    add(9, 0, 0, "same", "u");
    add(3, 0, 1, "Same", "u");
    add(5, 0, 2, "same", "u");
    bool changed = true;
    QString error;
    QVERIFY(FeedOrder::sortByName(db, 0, changed, error));
    QVERIFY(!changed);
    QCOMPARE(order(0), QString("9,3,5"));
    QVERIFY(FeedOrder::sortByName(db, 77, changed, error));
    QVERIFY(!changed);
  }

  void rollback()
  {
    add(1, 0, 0, "b", "u");
    add(2, 0, 1, "c", "u");
    add(3, 0, 2, "a", "u");
    QSqlQuery q(db);
    QVERIFY(q.exec("CREATE TRIGGER fail BEFORE UPDATE ON feeds WHEN NEW.id=2 "
                   "BEGIN SELECT RAISE(ABORT,'sort failed'); END"));
    bool changed = true;
    QString error;
    QVERIFY(!FeedOrder::sortByName(db, 0, changed, error));
    QVERIFY(!changed);
    QVERIFY(error.contains("sort failed"));
    QCOMPARE(order(0), QString("1,2,3"));
  }
};

QTEST_GUILESS_MAIN(FeedSortTest)
#include "test_feedsort.moc"
