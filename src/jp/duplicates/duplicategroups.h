// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef DUPLICATEGROUPS_H
#define DUPLICATEGROUPS_H

#include "jp/duplicates/duplicatenews.h"

#include <QList>

#include <functional>

// 1つのニュース一覧の、重複記事のまとめ。NewsModelが持つ
class DuplicateGroups
{
public:
  static constexpr int CountRole = Qt::UserRole + 100;

  // 未設定なら、まとめない（クリーンアップの一覧など）
  std::function<bool()> allowed;

  // 一覧を読み込む前に呼ぶ
  void refresh(const QSqlDatabase &db, const QString &filter, int currentId);
  // 一覧の抽出条件に足す条件。なければ空
  QString exclusion() const { return exclusion_; }

  QVector<DuplicateNews::Article> hidden(int representative) const { return groups_.hidden.value(representative); }
  QList<int> hiddenIds(int representative) const;
  int count(int representative) const;
  int hiddenCount() const { return groups_.representative.size(); }
  // 一覧に出ていない記事のIDを、代表のIDに読み替える
  int representative(int id) const { return groups_.representative.value(id, id); }
  // 次の読み込みから、この記事を代表にする
  void prefer(int id);
  // 記憶している状態を既読にし、未読だった記事を返す
  QVector<DuplicateNews::Article> takeUnread(int representative);

private:
  DuplicateNews::Groups groups_;
  QSet<int> preferred_;
  QString filter_;
  QString exclusion_;
};

#endif // DUPLICATEGROUPS_H
