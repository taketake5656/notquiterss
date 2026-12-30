// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef FULLTEXTSTORE_H
#define FULLTEXTSTORE_H

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVector>

// 全文と、その表示の設定の保存。feeds_exとnews_exに jp. を付けた名前で置く。
// 元の本文（newsのdescriptionとcontent）は変えない。
// dbには、呼び出し元のスレッドが所有する接続を渡す
namespace FullTextStore {
struct FeedOptions {
  bool full = false;     // 記事ページから取得した全文を表示する
  bool onUpdate = false; // 記事を開く前に、フィードの更新時に取得する
  QString xpath;         // 本文の位置。空なら自動で判定する
};
FeedOptions feedOptions(const QSqlDatabase &db, int feedId);
bool saveFeedOptions(QSqlDatabase db, int feedId, const FeedOptions &options, QString *error = nullptr);
// 抜粋に戻すと、保存した全文を消す。記事ごとに全文を選んだものは残す
// 複数のフィードの表示だけを切り替える。取得時期と本文の位置は変えない
bool setFeedsFull(QSqlDatabase db, const QList<int> &feedIds, bool full, QString *error = nullptr);

struct ArticleState {
  int feedId = 0;      // 0なら記事がない
  bool full = false;   // 全文を表示する記事か。記事ごとの選択を、フィードの設定より優先する
  bool stored = false; // 全文を保存済みか
};
ArticleState articleState(const QSqlDatabase &db, int newsId);
// この記事だけの選択。フィードの設定と同じなら、選択を残さない。抜粋に戻すと、保存した全文を消す
bool setArticleFull(QSqlDatabase db, int newsId, bool full);
// 取得中に削除された記事と、抜粋に戻した記事には保存しない
bool saveText(QSqlDatabase db, int newsId, const QString &html);

// 記事のURLを決めるための、フィードのURLと本文の位置
struct FeedSource {
  QUrl feedUrl;
  QUrl homepage;
  QString xpath;
};
FeedSource feedSource(const QSqlDatabase &db, int feedId);

struct Article {
  int id = 0;
  QString link;
  QString title;
};
// 更新時に取得するフィードの、全文がない新しい記事
QVector<Article> missingTexts(const QSqlDatabase &db, int feedId, int limit);

// 全文を表示する記事の本文を、保存した全文に置き換える
void apply(const QSqlDatabase &db, QHash<int, QString> &bodies);
// 本文の下に出す説明。空なら消す。保存はしない。GUIスレッドだけで使う
void setNote(int newsId, const QString &text);

// 削除された記事の全文と選択、抜粋で表示する記事の全文を消す
bool removeOrphans(QSqlQuery &query);
// cutoffより古い記事の全文だけを消す。スター付きは残す。countに件数を返す
bool removeOld(QSqlQuery &query, const QStringList &feedIds, const QDateTime &cutoff, int &count);
}

#endif // FULLTEXTSTORE_H
