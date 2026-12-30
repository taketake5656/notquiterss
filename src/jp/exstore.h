// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef EXSTORE_H
#define EXSTORE_H

#include <QSqlDatabase>
#include <QString>

// feeds_exに置く独自データの読み書き。
// dbには、呼び出し元のスレッドが所有する接続を渡す
namespace ExStore {
QString feedValue(const QSqlDatabase &db, int feedId, const QString &name);
// 同じ名前の行を1つだけにする。valueが空なら行を消す
bool setFeedValue(QSqlDatabase db, int feedId, const QString &name, const QString &value);
}

#endif // EXSTORE_H
