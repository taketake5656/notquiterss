// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef ARTICLEEXTRACTOR_H
#define ARTICLEEXTRACTOR_H

#include <QByteArray>
#include <QString>
#include <QUrl>

// 記事ページのHTMLから本文だけを取り出す。通信と画面には依存しない。
// 結果は無害化していない。表示するときに必ず ArticleContent::sanitize() を通す
namespace ArticleExtractor {
// 応答の文字コードを、HTTPヘッダ、ページ内の指定の順に調べて変換する
QString decode(const QByteArray &data, const QByteArray &contentType);

struct Options {
  QUrl url;       // 相対URLの基準
  QString title;  // 本文の先頭に重ねて出さない題名
  QString xpath;  // 本文の位置。空、または見つからなければ自動で判定する
};
// 本文を見つけられなければ空を返す
QString extract(const QString &page, const Options &options);
}

#endif // ARTICLEEXTRACTOR_H
