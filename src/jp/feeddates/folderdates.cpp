// SPDX-License-Identifier: GPL-3.0-or-later
#include "folderdates.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace {
const QString Subtree = QStringLiteral(
    "WITH RECURSIVE subtree(id) AS (SELECT id FROM feeds WHERE parentId = ? "
    "UNION SELECT f.id FROM feeds f JOIN subtree s ON f.parentId = s.id) ");
}

namespace FolderDates {
bool same(const Policy &a, const Policy &b)
{
  return a.mode == b.mode && (a.mode != Mode::Cutoff || a.cutoff == b.cutoff);
}

bool read(const QSqlDatabase &db, int folderId, Summary &summary, QString &error)
{
  summary = {};
  QSqlQuery q(db);
  if (!q.prepare(Subtree + QStringLiteral("SELECT id, addSingleNewsAnyDateOn, avoidedOldSingleNewsDateOn, "
                                          "avoidedOldSingleNewsDate FROM feeds "
                                          "WHERE id IN (SELECT id FROM subtree) AND xmlUrl != ''"))) {
    error = q.lastError().text();
    return false;
  }
  q.addBindValue(folderId);
  if (!q.exec()) {
    error = q.lastError().text();
    return false;
  }
  while (q.next()) {
    // 両方が有効なら、記事を追加するときと同じく「問わない」を優先する
    const Policy policy{q.value(1).toBool() ? Mode::Any : q.value(2).toBool() ? Mode::Cutoff : Mode::Global,
                        q.value(3).toDate()};
    if (summary.feeds.isEmpty()) summary.common = policy;
    else if (summary.common && !same(*summary.common, policy)) summary.common.reset();
    summary.feeds.append(q.value(0).toInt());
  }
  if (!q.lastError().isValid()) return true;
  error = q.lastError().text();
  return false;
}

bool write(QSqlQuery &q, int folderId, const Policy &policy)
{
  // 日付は、指定日を使うときだけ書き換える
  if (!q.prepare(Subtree + QStringLiteral("UPDATE feeds SET addSingleNewsAnyDateOn = ?, avoidedOldSingleNewsDateOn = ?, "
                                          "avoidedOldSingleNewsDate = COALESCE(?, avoidedOldSingleNewsDate) "
                                          "WHERE id IN (SELECT id FROM subtree) AND xmlUrl != ''"))) return false;
  q.addBindValue(folderId);
  q.addBindValue(policy.mode == Mode::Any ? 1 : 0);
  q.addBindValue(policy.mode == Mode::Cutoff ? 1 : 0);
  q.addBindValue(policy.mode == Mode::Cutoff ? QVariant(policy.cutoff) : QVariant());
  if (!q.exec()) return false;
  q.finish();
  return true;
}
}
