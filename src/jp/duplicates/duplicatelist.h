// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef DUPLICATELIST_H
#define DUPLICATELIST_H

#include <QSet>
#include <QVector>

class MainWindow;
class NewsTabWidget;
class QMenu;

// ニュース一覧での、重複記事のまとめの表示と操作
namespace DuplicateList {
// 件数の表示と、まとめる条件を一覧に付ける
void attach(NewsTabWidget *tab);
// まとめ方が変わったあとに読み込み直す。選択中の記事は保つ
void refresh(NewsTabWidget *tab);
void refreshAll(MainWindow *window);
void addViewMenuAction(MainWindow *window, QMenu *menu);
void addContextMenuAction(NewsTabWidget *tab, QMenu &menu);

// 代表を既読にしたとき、一覧に出ていない重複も既読にする
void markRead(NewsTabWidget *tab, const QVector<int> &representatives);
// 代表を削除するとき、一覧に出ていない重複も対象に加える。保護された記事は除く
void addToDelete(NewsTabWidget *tab, QVector<int> &ids, QSet<int> &feedIds);
}

#endif // DUPLICATELIST_H
