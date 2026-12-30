// SPDX-License-Identifier: GPL-3.0-or-later
#include "exstore.h"

#include "database/transaction.h"

namespace ExStore {
QString feedValue(const QSqlDatabase &db, int feedId, const QString &name)
{
  QSqlQuery q(db);
  if (!q.prepare(QStringLiteral("SELECT value FROM feeds_ex WHERE feedId=? AND name=? ORDER BY id LIMIT 1")))
    return {};
  q.addBindValue(feedId);
  q.addBindValue(name);
  return q.exec() && q.next() ? q.value(0).toString() : QString();
}

bool setFeedValue(QSqlDatabase db, int feedId, const QString &name, const QString &value)
{
  return DbTransaction::run(db, "Save feed extension", [&](QSqlQuery &q) {
    if (!q.prepare(QStringLiteral("DELETE FROM feeds_ex WHERE feedId=? AND name=?"))) return false;
    q.addBindValue(feedId);
    q.addBindValue(name);
    if (!q.exec()) return false;
    if (value.isEmpty()) return true;
    if (!q.prepare(QStringLiteral("INSERT INTO feeds_ex(feedId, name, value) VALUES (?, ?, ?)"))) return false;
    q.addBindValue(feedId);
    q.addBindValue(name);
    q.addBindValue(value);
    return q.exec();
  });
}
}
