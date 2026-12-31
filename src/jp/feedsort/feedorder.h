// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef FEEDORDER_H
#define FEEDORDER_H

class QSqlDatabase;
class QString;

// フォルダの直下を名前順に並べ替える
namespace FeedOrder {
// folderId が0なら一番上の階層。フォルダを先頭にまとめ、フォルダの中身は変えない。
// DBの使用権は呼び出し元が持つ
bool sortByName(QSqlDatabase db, int folderId, bool &changed, QString &error);
}

#endif // FEEDORDER_H
