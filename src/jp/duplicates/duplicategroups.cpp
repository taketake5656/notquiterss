// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/duplicates/duplicategroups.h"

#include "jp/duplicates/duplicateoption.h"

#include <QStringList>

void DuplicateGroups::refresh(const QSqlDatabase &db, const QString &filter, int currentId)
{
  if (filter != filter_) preferred_.clear();
  filter_ = filter;
  groups_ = {};
  exclusion_.clear();
  if (!allowed || !DuplicateOption::isEnabled() || !allowed()) return;
  if (!DuplicateNews::load(db, filter, DuplicateOption::byTitle(), preferred_, currentId, groups_)) {
    groups_ = {};
    return;
  }
  if (groups_.representative.isEmpty()) return;
  QStringList ids;
  ids.reserve(groups_.representative.size());
  for (auto it = groups_.representative.keyBegin(); it != groups_.representative.keyEnd(); ++it)
    ids.append(QString::number(*it));
  exclusion_ = QStringLiteral("id NOT IN (%1)").arg(ids.join(QLatin1Char(',')));
}

QList<int> DuplicateGroups::hiddenIds(int representative) const
{
  QList<int> ids;
  const auto members = groups_.hidden.constFind(representative);
  if (members == groups_.hidden.constEnd()) return ids;
  for (const auto &member : *members) ids.append(member.id);
  return ids;
}

int DuplicateGroups::count(int representative) const
{
  const auto members = groups_.hidden.constFind(representative);
  return members == groups_.hidden.constEnd() ? 0 : members->size();
}

void DuplicateGroups::prefer(int id)
{
  for (const int other : hiddenIds(representative(id))) preferred_.remove(other);
  preferred_.remove(representative(id));
  preferred_.insert(id);
}

QVector<DuplicateNews::Article> DuplicateGroups::takeUnread(int representative)
{
  QVector<DuplicateNews::Article> unread;
  const auto members = groups_.hidden.find(representative);
  if (members == groups_.hidden.end()) return unread;
  for (auto &member : *members) {
    if (!member.unread) continue;
    unread.append(member);
    member.unread = false;
  }
  return unread;
}
