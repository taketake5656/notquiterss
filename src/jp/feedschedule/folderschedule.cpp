// SPDX-License-Identifier: GPL-3.0-or-later
#include "folderschedule.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace {
const QString Subtree = QStringLiteral(
    "WITH RECURSIVE subtree(id) AS (SELECT id FROM feeds WHERE parentId = ? "
    "UNION SELECT f.id FROM feeds f JOIN subtree s ON f.parentId = s.id) ");
}

namespace FolderSchedule {
bool same(const FeedBulkSettings::Schedule &a, const FeedBulkSettings::Schedule &b)
{
  return a.mode == b.mode && (a.mode != 1 || (a.interval == b.interval && a.unit == b.unit));
}

bool read(const QSqlDatabase &db, int folderId, Summary &summary, QString &error)
{
  summary = {};
  QSqlQuery q(db);
  if (!q.prepare(Subtree + QStringLiteral("SELECT id, updateIntervalEnable, updateInterval, updateIntervalType "
                                          "FROM feeds WHERE id IN (SELECT id FROM subtree) AND xmlUrl != ''"))) {
    error = q.lastError().text();
    return false;
  }
  q.addBindValue(folderId);
  if (!q.exec()) {
    error = q.lastError().text();
    return false;
  }
  while (q.next()) {
    // 未設定は、全体の設定を使うのと同じ
    const FeedBulkSettings::Schedule schedule{q.value(1).isNull() ? -1 : q.value(1).toInt(),
                                              q.value(2).toInt(), q.value(3).toInt()};
    if (summary.feeds.isEmpty()) summary.common = schedule;
    else if (summary.common && !same(*summary.common, schedule)) summary.common.reset();
    summary.feeds.append(q.value(0).toInt());
  }
  if (!q.lastError().isValid()) return true;
  error = q.lastError().text();
  return false;
}

bool write(QSqlQuery &q, int folderId, const FeedBulkSettings::Schedule &schedule)
{
  if (!q.prepare(Subtree + QStringLiteral("UPDATE feeds SET updateIntervalEnable = ?, updateInterval = ?, "
                                          "updateIntervalType = ? WHERE id IN (SELECT id FROM subtree) "
                                          "AND xmlUrl != ''"))) return false;
  q.addBindValue(folderId);
  q.addBindValue(schedule.mode);
  q.addBindValue(schedule.interval);
  q.addBindValue(schedule.unit);
  if (!q.exec()) return false;
  q.finish();
  return true;
}
}
