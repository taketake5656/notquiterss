// SPDX-License-Identifier: GPL-3.0-or-later
#include "feedorder.h"

#include "database/transaction.h"
#include "feeds/feedcounters.h"

#include <QCollator>
#include <QList>
#include <QVariant>

#include <algorithm>

bool FeedOrder::sortByName(QSqlDatabase db, int folderId, bool &changed, QString &error)
{
  struct Item { int id; bool folder; QString name; };

  changed = false;
  bool modified = false;
  const bool ok = DbTransaction::run(db, "Sort feeds", [&](QSqlQuery &q) {
    // 絞り込みで隠れているフィードも含める
    q.setForwardOnly(true);
    if (!q.prepare("SELECT id, COALESCE(xmlUrl,'')='', text FROM feeds "
                   "WHERE parentId=? ORDER BY rowToParent")) return false;
    q.addBindValue(folderId);
    if (!q.exec()) return false;
    QList<Item> items;
    QList<int> before;
    while (q.next()) {
      items.append({q.value(0).toInt(), q.value(1).toBool(), q.value(2).toString().trimmed()});
      before.append(items.last().id);
    }
    if (q.lastError().isValid()) return false;
    q.finish();

    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true); // 「2」を「10」より前にする
    // 同じ名前は今の順番を保つ
    std::stable_sort(items.begin(), items.end(), [&collator](const Item &a, const Item &b) {
      if (a.folder != b.folder) return a.folder;
      return collator.compare(a.name, b.name) < 0;
    });

    QList<int> order;
    for (const Item &item : items) order.append(item.id);
    if (order == before) return true;
    if (!FeedCounters::writeSiblingOrder(db, order, nullptr, &error)) return false;
    modified = true;
    return true;
  }, &error);
  changed = ok && modified;
  return ok;
}
