// SPDX-License-Identifier: GPL-3.0-or-later
#include "quiterssmigration.h"

#include "database/databaseschema.h"
#include "database/pendingdatabase.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QUuid>

#include <memory>
#include <sqlite3.h>

#ifdef Q_OS_WIN
#include <windows.h>
#include <tlhelp32.h>
#endif

namespace {
using Handle = std::unique_ptr<sqlite3, decltype(&sqlite3_close)>;

struct Text {
  Q_DECLARE_TR_FUNCTIONS(QuiteRssMigration)
};

// 入れ替えが済んだかを、起動時に見分けるための印
const char idName[] = "jp.migration";

QString pendingDatabase(const QString &live) { return live + QStringLiteral(".bak"); }
QString pendingInfo(const QString &live) { return live + QStringLiteral(".migration.ini"); }

Handle open(const QString &path, int flags, QString &error)
{
  sqlite3 *raw = nullptr;
  const int rc = sqlite3_open_v2(path.toUtf8().constData(), &raw, flags, nullptr);
  Handle db(raw, sqlite3_close);
  if (rc != SQLITE_OK) {
    error = QString::fromUtf8(raw ? sqlite3_errmsg(raw) : sqlite3_errstr(rc));
    db.reset();
  }
  return db;
}

bool query(sqlite3 *db, const QByteArray &sql, QString &value, QString &error)
{
  sqlite3_stmt *statement = nullptr;
  int rc = sqlite3_prepare_v2(db, sql.constData(), -1, &statement, nullptr);
  if (rc == SQLITE_OK) rc = sqlite3_step(statement);
  if (rc == SQLITE_ROW)
    value = QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(statement, 0)));
  else if (rc == SQLITE_DONE)
    value.clear();
  else
    error = QString::fromUtf8(sqlite3_errmsg(db));
  sqlite3_finalize(statement);
  return rc == SQLITE_ROW || rc == SQLITE_DONE;
}

bool execute(sqlite3 *db, const QByteArray &sql, QString &error)
{
  if (sqlite3_exec(db, sql.constData(), nullptr, nullptr, nullptr) == SQLITE_OK) return true;
  error = QString::fromUtf8(sqlite3_errmsg(db));
  return false;
}

QByteArray quoted(QString text)
{
  return "'" + text.replace(QLatin1Char('\''), QLatin1String("''")).toUtf8() + "'";
}

bool count(sqlite3 *db, QuiteRssMigration::Counts &c, QString &error)
{
  const struct { int *value; const char *sql; } items[] = {
    {&c.feeds, "SELECT count(*) FROM feeds WHERE ifnull(xmlUrl, '')<>''"},
    {&c.folders, "SELECT count(*) FROM feeds WHERE ifnull(xmlUrl, '')=''"},
    {&c.articles, "SELECT count(*) FROM news WHERE deleted=0"},
    {&c.unread, "SELECT count(*) FROM news WHERE deleted=0 AND read=0"},
    {&c.starred, "SELECT count(*) FROM news WHERE deleted=0 AND starred=1"},
    {&c.labels, "SELECT count(*) FROM labels"},
    {&c.filters, "SELECT count(*) FROM filters"},
  };
  for (const auto &item : items) {
    QString value;
    if (!query(db, item.sql, value, error)) return false;
    *item.value = value.toInt();
  }
  return true;
}

QString migrationId(const QString &path)
{
  QString value, error;
  if (!QFileInfo(path).isFile()) return {};
  const Handle db = open(path, SQLITE_OPEN_READONLY, error);
  if (db) query(db.get(), QByteArray("SELECT value FROM info WHERE name='") + idName + "'", value, error);
  return value;
}

#ifdef Q_OS_WIN
bool usesFolder(DWORD process, const QString &folder)
{
  const HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process);
  if (!handle) return true; // 場所が分からなければ、使っているとみなす
  wchar_t path[32768];
  DWORD size = DWORD(std::size(path));
  const bool known = QueryFullProcessImageNameW(handle, 0, path, &size);
  CloseHandle(handle);
  if (!known) return true;
  // ポータブル版は実行ファイルと同じフォルダ、通常版は決まったフォルダを使う
  const QDir program = QFileInfo(QString::fromWCharArray(path, int(size))).dir();
  const QDir data = program.exists(QStringLiteral("portable.dat")) ? program : QDir(QuiteRssMigration::defaultFolder());
  return QFileInfo(data.path()) == QFileInfo(folder);
}
#endif

// 読み取り専用のファイルから写しても、コピーには書き込めるようにする
bool copyFile(const QString &from, const QString &to, QString &error)
{
  QFile file(from);
  if (!file.copy(to)) {
    error = Text::tr("Cannot copy %1: %2").arg(QDir::toNativeSeparators(from), file.errorString());
    return false;
  }
  QFile::setPermissions(to, QFile::permissions(to) | QFileDevice::WriteOwner | QFileDevice::WriteUser);
  return true;
}

// 両方のソースで、キーの名前と値の意味が同じと確認した設定
const char *const sameSettings[] = {
  // 更新
  "autoUpdatefeeds", "autoUpdatefeedsInterval", "autoUpdatefeedsTime", "autoUpdatefeedsStartUp",
  "avoidOldNews", "avoidedOldNewsDate",
  // 既読
  "markNewsReadOn", "markCurNewsRead", "markNewsReadTime", "markPrevNewsRead",
  "markReadSwitchingFeed", "markReadClosingTab", "markReadMinimize", "markIdenticalNewsRead",
  "notDeleteStarred", "notDeleteLabeled",
  // 通知
  "showNotifyOn", "screenNotify", "positionNotify", "transparencyNotify", "countShowNewsNotify",
  "widthTitleNewsNotify", "timeShowNewsNotify", "fullscreenModeNotify", "showNotifyInactiveApp",
  "onlySelectedFeeds", "showTitlesFeedsNotify", "showIconFeedNotify", "showButtonMarkAllNotify",
  "showButtonMarkReadNotify", "showButtonExBrowserNotify", "showButtonDeleteNotify", "closeNotify",
  "soundNewNews",
  // トレイ
  "showTrayIcon", "startingTray", "minimizingTray", "closingTray", "singleClickTray",
  "clearStatusNew", "emptyWorking",
  // 掃除
  "cleanupOnShutdown", "maxDayClearUp", "maxNewsClearUp", "dayClearUpOn", "newsClearUpOn",
  "readClearUp", "neverUnreadClearUp", "neverStarClearUp", "neverLabelClearUp", "cleanUpDeleted",
  "optimizeDB",
  // 表示
  "showMenuBar", "newsLayout", "browserPosition", "mainNewsFilter",
  "mainToolbarShow2", "feedsToolbarShow2", "newsToolbarShow", "toolBarStyle",
  // 外部ブラウザ
  "externalBrowserOn", "externalBrowser",
};

// 両方のアプリにある操作。ツールバーとショートカットで使う
const char *const sharedActions[] = {
  "newAct", "addFeedAct", "addFolderAct", "openNewTabAct", "deleteFeedAct", "importFeedsAct",
  "exportFeedsAct", "createBackupAct", "exitAct", "layoutToggle", "autoLoadImagesToggle",
  "printAct", "printPreviewAct", "savePageAsAct", "zoomInAct", "zoomOutAct", "zoomTo100Act",
  "updateFeedAct", "updateAllFeedsAct", "stopUpdateAct", "markAllFeedRead", "collapseAllFolderAct",
  "expandAllFolderAct", "markNewsRead", "markAllNewsRead", "showDownloadManagerAct",
  "showCleanUpWizardAct", "setNewsFiltersAct", "setFilterNewsAct", "optionsAct", "feedsFilter",
  "newsFilter", "openInExternalBrowserAct", "markStarAct", "deleteNewsAct", "deleteAllNewsAct",
  "restoreNewsAct", "restoreLastNewsAct", "markFeedRead", "feedProperties", "feedKeyUp",
  "feedKeyDownAct", "newsKeyUpAct", "newsKeyDownAct", "newsKeyPageUpAct", "newsKeyPageDownAct",
  "switchFocusAct", "switchFocusPrevAct", "visibleFeedsWidgetAct", "openDescriptionNewsAct",
  "findTextAct", "placeToTrayAct", "findFeedAct", "fullScreenAct", "stayOnTopAct",
  "newsLabelAction", "showLabelsMenuAct", "closeTabAct", "closeOtherTabsAct", "closeAllTabsAct",
  "nextTabAct", "prevTabAct", "reduceNewsListAct", "increaseNewsListAct", "nextUnreadNewsAct",
  "prevUnreadNewsAct", "openHomeFeedsAct", "copyLinkAct", "pageUpWebViewAct", "pageDownWebViewAct",
  "nextFolderAct", "prevFolderAct", "expandFolderAct", "settingPageLabelsAct", "shareMenuAct",
};

bool isSharedAction(const QString &name)
{
  static const QSet<QString> names = [] {
    QSet<QString> result;
    for (const char *action : sharedActions) result.insert(QLatin1String(action));
    return result;
  }();
  // ラベルの番号はDBと一緒に移る
  return names.contains(name) || name.startsWith(QLatin1String("labelAction_"));
}

QString convertToolBar(const QString &spec)
{
  QStringList result;
  for (const QString &name : spec.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
    const bool separator = name == QLatin1String("Separator");
    if (separator ? !result.isEmpty() && result.last() != name : isSharedAction(name)) result.append(name);
  }
  while (!result.isEmpty() && result.last() == QLatin1String("Separator")) result.removeLast();
  return result.join(QLatin1Char(','));
}

const char *const countKeys[] = {"feeds", "folders", "articles", "unread", "starred", "labels", "filters"};
int *countField(QuiteRssMigration::Counts &c, int index)
{
  int *const fields[] = {&c.feeds, &c.folders, &c.articles, &c.unread, &c.starred, &c.labels, &c.filters};
  return fields[index];
}
}

QString QuiteRssMigration::defaultFolder()
{
  return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation))
      .filePath(QStringLiteral("QuiteRss/QuiteRss"));
}

bool QuiteRssMigration::locate(const QString &folder, Source &source, QString &error)
{
  const QDir dir(folder);
  source = {};
  source.folder = dir.absolutePath();
  source.database = dir.absoluteFilePath(QStringLiteral("feeds.db"));
  if (folder.trimmed().isEmpty() || !QFileInfo(source.database).isFile()) {
    error = Text::tr("The folder does not contain a QuiteRSS database (feeds.db).");
    return false;
  }
  // ポータブル版は同じフォルダ、通常版はRoaming側にある
  const QStringList candidates{
    dir.absoluteFilePath(QStringLiteral("QuiteRss.ini")),
    qEnvironmentVariable("APPDATA") + QStringLiteral("/QuiteRss/QuiteRss.ini")};
  if (QFileInfo(candidates.first()).isFile())
    source.settings = candidates.first();
  else if (dir == QDir(defaultFolder()) && QFileInfo(candidates.last()).isFile())
    source.settings = candidates.last();
  return true;
}

bool QuiteRssMigration::isRunning(const QString &folder)
{
#ifdef Q_OS_WIN
  const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snapshot == INVALID_HANDLE_VALUE) return false;
  PROCESSENTRY32W entry;
  entry.dwSize = sizeof(entry);
  bool found = false;
  for (BOOL more = Process32FirstW(snapshot, &entry); more && !found; more = Process32NextW(snapshot, &entry))
    if (QString::fromWCharArray(entry.szExeFile).compare(QLatin1String("QuiteRSS.exe"), Qt::CaseInsensitive) == 0)
      found = usesFolder(entry.th32ProcessID, folder);
  CloseHandle(snapshot);
  return found;
#else
  Q_UNUSED(folder)
  return false;
#endif
}

bool QuiteRssMigration::readCounts(const QString &database, Counts &counts, QString &error)
{
  const Handle db = open(database, SQLITE_OPEN_READONLY, error);
  return db && count(db.get(), counts, error);
}

QVariantMap QuiteRssMigration::convertSettings(const QString &iniFile, const QString &sourceFolder, int &skipped)
{
  QVariantMap result;
  const QSettings ini(iniFile, QSettings::IniFormat);
  int used = 0;
  const auto put = [&](const QString &key, const QVariant &value) {
    result.insert(key, value);
    ++used;
  };
  const QString group = QStringLiteral("Settings/");
  for (const char *name : sameSettings) {
    const QString key = group + QLatin1String(name);
    if (ini.contains(key)) put(key, ini.value(key));
  }
  for (const char *name : {"mainToolBar", "feedsToolBar2", "newsToolBar"}) {
    // 引用符のない一覧は、QSettingsが文字列のリストとして返す
    const QString key = group + QLatin1String(name);
    const QString spec = convertToolBar(ini.value(key).toStringList().join(QLatin1Char(',')));
    if (!spec.isEmpty()) put(key, spec);
  }
  // 旧形式は名前、新形式はピクセル数
  const QMap<QString, int> sizes{{QStringLiteral("toolBarIconBig_"), 32},
                                 {QStringLiteral("toolBarIconNormal_"), 24},
                                 {QStringLiteral("toolBarIconSmall_"), 16}};
  for (const char *name : {"toolBarIconSize", "feedsToolBarIconSize", "newsToolBarIconSize"}) {
    const QString key = group + QLatin1String(name);
    const int size = sizes.value(ini.value(key).toString());
    if (size) put(key + QStringLiteral("Px"), size);
  }
  // 付属の音は相対パスで入っている。新しい側にも付属の音があるので移さない
  const QString soundKey = group + QStringLiteral("soundNotifyPath");
  const QString sound = ini.value(soundKey).toString();
  const QString soundFile = QDir(sourceFolder).absoluteFilePath(sound);
  if (!sound.isEmpty() && QDir::cleanPath(sound) != QLatin1String("sound/notification.wav") &&
      soundFile != QDir(sourceFolder).absoluteFilePath(QStringLiteral("sound/notification.wav")) &&
      QFileInfo(soundFile).isFile())
    put(soundKey, soundFile);

  // プロキシのパスワードは移さない
  if (ini.contains(QStringLiteral("networkProxy/type")))
    for (const char *name : {"type", "hostName", "port", "user"}) {
      const QString key = QStringLiteral("networkProxy/") + QLatin1String(name);
      if (ini.contains(key)) put(key, ini.value(key));
    }

  const QStringList keys = ini.allKeys();
  const QString shortcuts = QStringLiteral("Shortcuts/");
  for (const QString &key : keys)
    // 割り当てなし（空）も、新しい側の既定のキーと重ならないように移す
    if (key.startsWith(shortcuts) && isSharedAction(key.mid(shortcuts.size())))
      put(key, ini.value(key).toStringList().join(QLatin1Char(',')));

  skipped = int(keys.size()) - used;
  return result;
}

bool QuiteRssMigration::inspect(const Source &source, const QString &workFolder, Inspection &result, QString &error)
{
  result = {};
  result.source = source;
  const QFileInfo before(source.database);
  result.size = before.size();
  result.modified = before.lastModified();
  // コピーと、空き領域を詰めたDBの両方が入る大きさ
  const QStorageInfo storage(workFolder);
  if (storage.isValid() && storage.bytesAvailable() < result.size * 2 + 64 * 1024 * 1024) {
    error = Text::tr("There is not enough free disk space to copy the QuiteRSS database.");
    return false;
  }

  const QDir work(workFolder);
  result.workDatabase = work.absoluteFilePath(QStringLiteral("source.db"));
  if (!copyFile(source.database, result.workDatabase, error)) return false;
  // 前回の異常終了で残った記録があれば、コピーの側で反映させる
  for (const char *suffix : {"-journal", "-wal"})
    if (QFileInfo(source.database + QLatin1String(suffix)).size() > 0 &&
        !copyFile(source.database + QLatin1String(suffix), result.workDatabase + QLatin1String(suffix), error))
      return false;
  const QFileInfo after(source.database);
  if (after.size() != result.size || after.lastModified() != result.modified) {
    error = Text::tr("The QuiteRSS database changed while it was being copied. Close QuiteRSS and try again.");
    return false;
  }

  const Handle db = open(result.workDatabase, SQLITE_OPEN_READWRITE, error);
  if (!db) return false;
  QString value;
  if (!query(db.get(), "PRAGMA quick_check", value, error)) return false;
  if (value != QLatin1String("ok")) {
    error = Text::tr("The QuiteRSS database is damaged: %1").arg(value);
    return false;
  }
  if (!query(db.get(), DatabaseSchema::versionQuery, value, error)) return false;
  if (!DatabaseSchema::supported(value.toLongLong(), error)) return false;
  if (!count(db.get(), result.counts, error) ||
      !query(db.get(), "SELECT count(*) FROM passwords", value, error)) return false;
  result.passwords = value.toInt();

  if (!source.settings.isEmpty()) {
    const QString ini = work.absoluteFilePath(QStringLiteral("source.ini"));
    if (!copyFile(source.settings, ini, error)) return false;
    result.settings = convertSettings(ini, source.folder, result.skippedSettings);
    // プロキシの認証情報などを含むので、読み終えたら消す
    QFile::remove(ini);
  }
  return true;
}

bool QuiteRssMigration::schedule(const Inspection &inspection, bool withSettings,
                                 const QString &liveDatabase, QString &error)
{
  const QFileInfo current(inspection.source.database);
  if (current.size() != inspection.size || current.lastModified() != inspection.modified) {
    error = Text::tr("The QuiteRSS data has changed since it was checked. Check it again.");
    return false;
  }
  const QString pending = pendingDatabase(liveDatabase);
  if (QFileInfo::exists(pending)) {
    error = Text::tr("Another database replacement is already waiting: %1").arg(QDir::toNativeSeparators(pending));
    return false;
  }

  const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
  const QString prepared = QFileInfo(inspection.workDatabase).dir().absoluteFilePath(QStringLiteral("prepared.db"));
  QFile::remove(prepared);
  {
    const Handle db = open(inspection.workDatabase, SQLITE_OPEN_READWRITE, error);
    // 消したパスワードが空き領域に残らないよう、詰め直したものだけを使う
    if (!db || !execute(db.get(), "BEGIN IMMEDIATE", error) ||
        !execute(db.get(), "DELETE FROM passwords", error) ||
        !execute(db.get(), QByteArray("DELETE FROM info WHERE name='") + idName + "'", error) ||
        !execute(db.get(), QByteArray("INSERT INTO info(name, value) VALUES('") + idName + "', " + quoted(id) + ")", error) ||
        !execute(db.get(), "COMMIT", error) ||
        !execute(db.get(), "VACUUM INTO " + quoted(prepared), error)) return false;
  }
  Counts counts;
  if (!readCounts(prepared, counts, error)) return false;
  if (counts != inspection.counts) {
    error = Text::tr("The prepared database does not match the QuiteRSS database.");
    return false;
  }

  // 情報を先に書く。DBだけが置かれて、設定が移らない状態を作らない
  const QString infoPath = pendingInfo(liveDatabase);
  QFile::remove(infoPath);
  {
    QSettings info(infoPath, QSettings::IniFormat);
    info.setValue(QStringLiteral("id"), id);
    for (int i = 0; i < int(std::size(countKeys)); ++i)
      info.setValue(QStringLiteral("counts/") + QLatin1String(countKeys[i]), *countField(counts, i));
    if (withSettings)
      for (auto it = inspection.settings.cbegin(); it != inspection.settings.cend(); ++it)
        info.setValue(QStringLiteral("values/") + it.key(), it.value());
    info.sync();
    if (info.status() != QSettings::NoError) {
      error = Text::tr("Cannot write %1.").arg(QDir::toNativeSeparators(infoPath));
      return false;
    }
  }
  QFile file(prepared);
  if (!file.rename(pending)) {
    error = Text::tr("Cannot write %1.").arg(QDir::toNativeSeparators(pending));
    QFile::remove(infoPath);
    return false;
  }
  return true;
}

bool QuiteRssMigration::isScheduled(const QString &liveDatabase)
{
  const QString infoPath = pendingInfo(liveDatabase);
  if (!QFileInfo::exists(infoPath)) return false;
  const QString id = QSettings(infoPath, QSettings::IniFormat).value(QStringLiteral("id")).toString();
  return !id.isEmpty() && migrationId(pendingDatabase(liveDatabase)) == id;
}

bool QuiteRssMigration::cancelScheduled(const QString &liveDatabase)
{
  // 自分が置いたDBだけを消す
  if (isScheduled(liveDatabase) && !QFile::remove(pendingDatabase(liveDatabase))) return false;
  return !QFileInfo::exists(pendingInfo(liveDatabase)) || QFile::remove(pendingInfo(liveDatabase));
}

QuiteRssMigration::Startup QuiteRssMigration::installScheduled(const QString &liveDatabase)
{
  Startup result;
  const QString infoPath = pendingInfo(liveDatabase);
  if (!QFileInfo::exists(infoPath)) return result;

  const QSettings info(infoPath, QSettings::IniFormat);
  const QString id = info.value(QStringLiteral("id")).toString();
  // DBの版は、この後の通常の起動処理で上げる。設定を読む前なので、ここでは行わない
  if (isScheduled(liveDatabase))
    PendingDatabase::install(liveDatabase, result.error, [](const QString &, QString &) { return true; });
  // 入れ替えた直後に落ちた場合も、印が一致すれば設定の保存から続ける
  if (id.isEmpty() || migrationId(liveDatabase) != id) {
    result.outcome = Outcome::Failed;
    if (result.error.isEmpty()) result.error = Text::tr("The prepared database is missing or damaged.");
    if (!cancelScheduled(liveDatabase)) finishStartup(liveDatabase);
    return result;
  }
  result.outcome = Outcome::Installed;
  result.error.clear();
  for (int i = 0; i < int(std::size(countKeys)); ++i)
    *countField(result.expected, i) =
        info.value(QStringLiteral("counts/") + QLatin1String(countKeys[i])).toInt();
  readCounts(liveDatabase, result.installed, result.error);
  const QString prefix = QStringLiteral("values/");
  for (const QString &key : info.allKeys())
    if (key.startsWith(prefix)) result.settings.insert(key.mid(prefix.size()), info.value(key));
  return result;
}

void QuiteRssMigration::finishStartup(const QString &liveDatabase)
{
  QFile::remove(pendingInfo(liveDatabase));
}
