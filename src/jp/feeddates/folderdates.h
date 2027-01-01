// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef FOLDERDATES_H
#define FOLDERDATES_H

#include <QDate>
#include <QList>
#include <QSqlDatabase>

#include <optional>

class QSqlQuery;

// フォルダの中（下の階層も含む）の全フィードの「配信日」の設定を、まとめて読み書きする。
// 設定はフィードごとに持ち、フォルダの行には保存しない
namespace FolderDates {
enum class Mode { Any, Global, Cutoff }; // 配信日を問わない、全体の設定、指定日より前を除く
struct Policy {
  Mode mode = Mode::Any;
  QDate cutoff; // Cutoffのときだけ使う
};
struct Summary {
  QList<int> feeds;
  std::optional<Policy> common; // 設定がそろっていないときは空
};

bool same(const Policy &a, const Policy &b);
bool read(const QSqlDatabase &db, int folderId, Summary &summary, QString &error);
// トランザクションは呼び出し元で始める
bool write(QSqlQuery &q, int folderId, const Policy &policy);
}

#endif // FOLDERDATES_H
