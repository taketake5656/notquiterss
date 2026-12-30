// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef DUPLICATENEWS_H
#define DUPLICATENEWS_H

#include <QHash>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QString>
#include <QVector>

#include <functional>

// 重複記事の判定。画面には依存しない。
// dbとqueryには、呼び出し元のスレッドが所有する接続を渡す
namespace DuplicateNews {
struct Article {
  int id = 0;
  int feedId = 0;
  QString link;
  QString title;
  QString published;
  QString label;
  bool unread = false;
  bool starred = false;
};

struct Groups {
  QHash<int, QVector<Article>> hidden; // 代表のID → 一覧に出さない記事
  QHash<int, int> representative;      // 一覧に出さない記事のID → 代表のID
};

// 比較用のURL。記事を特定できないURLでは空を返す
QString key(const QString &link);
// 記号と空白の違いを除いた題名
QString normalizedTitle(const QString &title);
// 題名だけでまとめるときの、比較用の題名。短すぎる題名では空を返す
QString titleKey(const QString &title);

// isArticleLinkには、サイトのトップページなどを除く判定を渡す
// 同じURLの記事をまとめる。ただし、同じフィードが同じURLで題名の違う記事を出していれば、
// URLでは記事を特定できないので、題名も同じものだけをまとめる。
// preferredは一覧から選んだ記事、currentは開いている記事
Groups group(const QVector<Article> &articles, bool byTitle, const QSet<int> &preferred, int current,
             const std::function<bool(const Article &)> &isArticleLink);
bool load(const QSqlDatabase &db, const QString &filter, bool byTitle,
          const QSet<int> &preferred, int current, Groups &groups);

// これから追加する記事の重複を、すでに読んだか
bool isAlreadyRead(QSqlQuery &query, const Article &article, const QString &feedUrl, const QString &homepage);
// scopeの範囲で、articleIdの重複の未読記事を既読にする
bool markSameRead(QSqlQuery &query, int articleId, const QString &scope);
}

#endif // DUPLICATENEWS_H
