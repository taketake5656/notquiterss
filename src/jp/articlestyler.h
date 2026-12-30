// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef JP_ARTICLESTYLER_H
#define JP_ARTICLESTYLER_H

#include <QString>

// 記事のHTMLの整形中に、要素ごとの見た目を決める。openとcloseは必ず対で呼ぶ
class ArticleStyler
{
public:
  struct Element {
    QString css;    // 要素のstyle属性に足す
    QString before; // 要素の前後に出力する（枠と背景）
    QString after;
  };
  virtual ~ArticleStyler() = default;
  virtual Element open(const QString &tag, const QString &style,
                       const QString &color, const QString &background,
                       const QString &align) = 0;
  virtual void close() = 0;
};

#endif // JP_ARTICLESTYLER_H
