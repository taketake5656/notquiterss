// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/migration/quiterssmigration.h"

#include <QCryptographicHash>
#include <QDate>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

#include <sqlite3.h>

using namespace QuiteRssMigration;

namespace {
bool execute(const QString &path, const QByteArray &sql)
{
  sqlite3 *db = nullptr;
  bool ok = sqlite3_open(path.toUtf8().constData(), &db) == SQLITE_OK;
  ok = ok && sqlite3_exec(db, sql.constData(), nullptr, nullptr, nullptr) == SQLITE_OK;
  if (!ok) qWarning() << sqlite3_errmsg(db);
  sqlite3_close(db);
  return ok;
}

QByteArray schema(int version = 17)
{
  return "CREATE TABLE feeds(id integer primary key, text varchar, xmlUrl varchar, parentId integer);"
         "CREATE TABLE news(id integer primary key, feedId integer, read integer, starred integer, deleted integer);"
         "CREATE TABLE labels(id integer primary key, name varchar);"
         "CREATE TABLE filters(id integer primary key, name varchar);"
         "CREATE TABLE passwords(id integer primary key, server varchar, username varchar, password varchar);"
         "CREATE TABLE info(id integer primary key, name varchar, value varchar);"
         "INSERT INTO info(name, value) VALUES('version', '" + QByteArray::number(version) + "');";
}

QByteArray hash(const QString &path)
{
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) return {};
  return QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256);
}
}

class MigrationTest : public QObject
{
  Q_OBJECT
private:
  QTemporaryDir dir_;
  QString old_, live_, work_;

  Source source() const
  {
    Source s;
    QString error;
    locate(old_, s, error);
    return s;
  }

private slots:
  void init()
  {
    static int number = 0;
    const QDir root(dir_.filePath(QString::number(++number)));
    old_ = root.filePath("old");
    work_ = root.filePath("work");
    live_ = root.filePath("new/feeds.db");
    for (const QString &d : {old_, work_, root.filePath("new")}) QVERIFY(QDir().mkpath(d));
    QVERIFY(execute(old_ + "/feeds.db", schema() +
        "INSERT INTO feeds VALUES(1,'folder','',0),(2,'a','https://a.example/rss',1),(3,'b','https://b.example/rss',0),(4,'n',NULL,0);"
        "INSERT INTO news VALUES(1,2,0,0,0),(2,2,2,1,0),(3,3,0,0,0),(4,3,0,1,1),(5,3,'',0,2);"
        "INSERT INTO labels(name) VALUES('x'); INSERT INTO filters(name) VALUES('f'),('g');"
        "INSERT INTO passwords(server,username,password) VALUES('s','u','SECRET-VALUE');"));
    QVERIFY(execute(live_, schema() + "INSERT INTO feeds VALUES(1,'mine','https://mine.example/rss',0);"));
    QFile ini(old_ + "/QuiteRss.ini");
    QVERIFY(ini.open(QIODevice::WriteOnly));
    ini.write("[General]\nGeometryState=1\n[Settings]\ncleanupOnShutdown=false\nformatData=dd.MM.yy\n"
              "[networkProxy]\ntype=3\nhostName=proxy.example\nport=8118\nuser=u\npassword=HIDDEN\n");
  }

  void countsAndOriginalIsUntouched()
  {
    const QByteArray db = hash(old_ + "/feeds.db"), ini = hash(old_ + "/QuiteRss.ini");
    Inspection i;
    QString error;
    QVERIFY2(inspect(source(), work_, i, error), qPrintable(error));
    QCOMPARE(i.counts.feeds, 2);
    QCOMPARE(i.counts.folders, 2);
    QCOMPARE(i.counts.articles, 3);
    QCOMPARE(i.counts.unread, 2);
    QCOMPARE(i.counts.starred, 1);
    QCOMPARE(i.counts.labels, 1);
    QCOMPARE(i.counts.filters, 2);
    QCOMPARE(i.passwords, 1);
    QVERIFY2(schedule(i, true, live_, error), qPrintable(error));
    QCOMPARE(hash(old_ + "/feeds.db"), db);
    QCOMPARE(hash(old_ + "/QuiteRss.ini"), ini);
    QCOMPARE(QDir(old_).entryList(QDir::Files).size(), 2);
  }

  void installReplacesDatabaseAndDropsPasswords()
  {
    Inspection i;
    QString error;
    QVERIFY(inspect(source(), work_, i, error));
    QVERIFY(schedule(i, true, live_, error));
    QVERIFY(isScheduled(live_));
    const Startup s = installScheduled(live_);
    QVERIFY(s.outcome == Outcome::Installed);
    QVERIFY(s.installed == i.counts);
    QVERIFY(s.expected == i.counts);
    QCOMPARE(s.settings.value("Settings/cleanupOnShutdown").toBool(), false);
    QCOMPARE(s.settings.value("networkProxy/port").toInt(), 8118);
    QFile file(live_);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(!file.readAll().contains("SECRET-VALUE"));

    // 設定を保存する前に落ちても、次の起動で続きから行う
    QVERIFY(installScheduled(live_).outcome == Outcome::Installed);
    finishStartup(live_);
    QVERIFY(installScheduled(live_).outcome == Outcome::None);
    QCOMPARE(QDir(QFileInfo(live_).path()).entryList(QDir::Files), QStringList{"feeds.db"});
  }

  void withoutSettings()
  {
    Inspection i;
    QString error;
    QVERIFY(inspect(source(), work_, i, error));
    QVERIFY(schedule(i, false, live_, error));
    const Startup s = installScheduled(live_);
    QVERIFY(s.outcome == Outcome::Installed);
    QVERIFY(s.settings.isEmpty());
  }

  void damagedReplacementKeepsCurrentData()
  {
    Inspection i;
    QString error;
    QVERIFY(inspect(source(), work_, i, error));
    QVERIFY(schedule(i, true, live_, error));
    const QByteArray before = hash(live_);
    QFile pending(live_ + ".bak");
    QVERIFY(pending.open(QIODevice::ReadWrite));
    // 先頭と印は残し、feedsの表だけを壊す
    pending.seek(4096);
    pending.write(QByteArray(4096, '\xff'));
    pending.close();
    const Startup s = installScheduled(live_);
    QVERIFY(s.outcome == Outcome::Failed);
    QVERIFY(!s.error.isEmpty());
    QCOMPARE(hash(live_), before);
    QVERIFY(!QFile::exists(live_ + ".migration.ini"));
    QVERIFY(installScheduled(live_).outcome == Outcome::None);
  }

  void missingReplacementKeepsCurrentData()
  {
    Inspection i;
    QString error;
    QVERIFY(inspect(source(), work_, i, error));
    QVERIFY(schedule(i, true, live_, error));
    QVERIFY(QFile::remove(live_ + ".bak"));
    const QByteArray before = hash(live_);
    QVERIFY(installScheduled(live_).outcome == Outcome::Failed);
    QCOMPARE(hash(live_), before);
  }

  void cancelAndForeignReplacement()
  {
    Inspection i;
    QString error;
    QVERIFY(inspect(source(), work_, i, error));
    QVERIFY(schedule(i, true, live_, error));
    QVERIFY(!schedule(i, true, live_, error)); // 二重には予約しない
    QVERIFY(cancelScheduled(live_));
    QVERIFY(!QFile::exists(live_ + ".bak"));
    // 利用者が自分で置いた復元用のDBには触れない
    QVERIFY(execute(live_ + ".bak", schema()));
    QVERIFY(!schedule(i, true, live_, error));
    QVERIFY(!isScheduled(live_));
    QVERIFY(cancelScheduled(live_));
    QVERIFY(QFile::exists(live_ + ".bak"));
  }

  void rejectsUnusableSources()
  {
    Source s;
    Inspection i;
    QString error;
    QVERIFY(!locate(work_, s, error));
    QVERIFY(!locate(QString(), s, error));

    QVERIFY(execute(old_ + "/feeds.db", "UPDATE info SET value='18'"));
    QVERIFY(!inspect(source(), work_, i, error));
    QVERIFY(error.contains("18"));

    QFile file(old_ + "/feeds.db");
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QByteArray(8192, 'x'));
    file.close();
    QVERIFY(QDir(work_).removeRecursively() && QDir().mkpath(work_));
    QVERIFY(!inspect(source(), work_, i, error));
    QVERIFY(!error.isEmpty());
  }

  void rejectsChangedSource()
  {
    Inspection i;
    QString error;
    QVERIFY(inspect(source(), work_, i, error));
    QTest::qWait(20);
    QVERIFY(execute(old_ + "/feeds.db", "INSERT INTO labels(name) VALUES('later')"));
    QVERIFY(!schedule(i, true, live_, error));
    QVERIFY(!QFile::exists(live_ + ".bak"));
  }

  void settings()
  {
    const QString ini = work_ + "/s.ini";
    QFile file(ini);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("[Settings]\n"
               "mainToolBar=\"newAct,Separator,openInBrowserAct,Separator,markFeedRead,Separator\"\n"
               "newsToolBar=markNewsRead,unknownAct,markStarAct\n"
               "toolBarIconSize=toolBarIconSmall_\nnewsToolBarIconSize=toolBarIconBig_\n"
               "soundNotifyPath=sound/notification.wav\nformatData=dd.MM.yy\nnewsFontFamily=X\n"
               "externalBrowserOn=2\nexternalBrowser=C:/Program Files/B/b.exe\n"
               "avoidOldNews=true\navoidedOldNewsDate=@Variant(\\0\\0\\0\\xe\\0%\\x8dr)\n"
               "[Color]\nlinkColor=#000000\n"
               "[networkProxy]\ntype=3\nhostName=p\nport=1\nuser=\npassword=HIDDEN\n"
               "[Shortcuts]\nexitAct=\nmarkFeedRead=Ctrl+Q\nopenInBrowserAct=Space\nlabelAction_7=Ctrl+1\noptionsAct=\"Ctrl+,\"\n");
    file.close();
    int skipped = 0;
    const QVariantMap m = convertSettings(ini, old_, skipped);
    QCOMPARE(m.value("Settings/mainToolBar").toString(), QString("newAct,Separator,markFeedRead"));
    QCOMPARE(m.value("Settings/newsToolBar").toString(), QString("markNewsRead,markStarAct"));
    QCOMPARE(m.value("Settings/toolBarIconSizePx").toInt(), 16);
    QCOMPARE(m.value("Settings/newsToolBarIconSizePx").toInt(), 32);
    QVERIFY(!m.contains("Settings/feedsToolBarIconSizePx"));
    QVERIFY(!m.contains("Settings/soundNotifyPath"));
    QVERIFY(!m.contains("Settings/formatData"));
    QVERIFY(!m.contains("Settings/newsFontFamily"));
    QVERIFY(!m.contains("Color/linkColor"));
    QCOMPARE(m.value("Settings/externalBrowser").toString(), QString("C:/Program Files/B/b.exe"));
    QVERIFY(m.value("Settings/avoidedOldNewsDate").toDate().isValid());
    QVERIFY(m.contains("networkProxy/hostName"));
    QVERIFY(!m.contains("networkProxy/password"));
    // 既定のCtrl+Qと重ならないよう、空の割り当ても移す
    QVERIFY(m.contains("Shortcuts/exitAct"));
    QCOMPARE(m.value("Shortcuts/exitAct").toString(), QString());
    QCOMPARE(m.value("Shortcuts/markFeedRead").toString(), QString("Ctrl+Q"));
    QCOMPARE(m.value("Shortcuts/optionsAct").toString(), QString("Ctrl+,"));
    QVERIFY(m.contains("Shortcuts/labelAction_7"));
    QVERIFY(!m.contains("Shortcuts/openInBrowserAct"));
    QCOMPARE(skipped, 6);
  }
};

QTEST_GUILESS_MAIN(MigrationTest)
#include "test_migration.moc"
