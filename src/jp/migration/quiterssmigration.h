// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef QUITERSSMIGRATION_H
#define QUITERSSMIGRATION_H

#include <QDateTime>
#include <QString>
#include <QVariantMap>

// QuiteRSSのデータの移行。画面に依存しない部分。
// 移行元は読み取りだけ行い、作業はすべてコピーに対して行う
namespace QuiteRssMigration {
struct Source {
  QString database;
  QString settings;   // 見つからなければ空
  QString folder;     // 設定の相対パスの基準
};

struct Counts {
  int feeds = 0;
  int folders = 0;
  int articles = 0;   // 削除済みを除く
  int unread = 0;
  int starred = 0;
  int labels = 0;
  int filters = 0;
  bool operator==(const Counts &o) const
  {
    return feeds == o.feeds && folders == o.folders && articles == o.articles &&
           unread == o.unread && starred == o.starred && labels == o.labels && filters == o.filters;
  }
  bool operator!=(const Counts &o) const { return !(*this == o); }
};

struct Inspection {
  Source source;
  qint64 size = 0;         // 調べた時点の移行元。後で変わっていないかを見る
  QDateTime modified;
  QString workDatabase;    // 作業用のコピー
  Counts counts;
  int passwords = 0;       // 移行しない件数
  QVariantMap settings;    // 変換後のキーと値
  int skippedSettings = 0; // 移行しない件数
};

enum class Outcome { None, Installed, Failed };
struct Startup {
  Outcome outcome = Outcome::None;
  QString error;
  Counts expected;
  Counts installed;
  QVariantMap settings;
};

// 通常版のデータのフォルダ
QString defaultFolder();
bool locate(const QString &folder, Source &source, QString &error);
// folderのデータを使っているQuiteRSSが起動しているか
bool isRunning(const QString &folder);

// 移行元をworkFolderにコピーして調べる
bool inspect(const Source &source, const QString &workFolder, Inspection &result, QString &error);
bool readCounts(const QString &database, Counts &counts, QString &error);
QVariantMap convertSettings(const QString &iniFile, const QString &sourceFolder, int &skipped);

// 次の起動で入れ替わるように置く
bool schedule(const Inspection &inspection, bool withSettings, const QString &liveDatabase, QString &error);
bool isScheduled(const QString &liveDatabase);
bool cancelScheduled(const QString &liveDatabase);

// 起動時、DBを開く前に呼ぶ。失敗したら予約を取り消し、元のデータのまま続ける。
// Installedなら、設定を保存した後に finishStartup() を呼ぶ
Startup installScheduled(const QString &liveDatabase);
void finishStartup(const QString &liveDatabase);
}

#endif // QUITERSSMIGRATION_H
