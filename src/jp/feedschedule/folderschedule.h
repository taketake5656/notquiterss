// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef FOLDERSCHEDULE_H
#define FOLDERSCHEDULE_H

#include "feeds/feedbulksettings.h"

#include <QList>
#include <QSqlDatabase>

#include <optional>

class QSqlQuery;

// フォルダの中（下の階層も含む）の全フィードの更新間隔を、まとめて読み書きする。
// 更新間隔はフィードごとに持ち、フォルダの行には保存しない
namespace FolderSchedule {
struct Summary {
  QList<int> feeds;
  std::optional<FeedBulkSettings::Schedule> common; // 設定がそろっていないときは空
};

// 間隔の値は、個別の間隔を使うときだけ比べる
bool same(const FeedBulkSettings::Schedule &a, const FeedBulkSettings::Schedule &b);
bool read(const QSqlDatabase &db, int folderId, Summary &summary, QString &error);
// トランザクションは呼び出し元で始める
bool write(QSqlQuery &q, int folderId, const FeedBulkSettings::Schedule &schedule);
}

#endif // FOLDERSCHEDULE_H
