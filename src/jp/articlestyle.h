// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef JP_ARTICLESTYLE_H
#define JP_ARTICLESTYLE_H

#include "jp/articlestyler.h"

#include <QColor>
#include <QVector>

// 記事が指定した文字色、背景色、枠、余白を残す。
// 背景と見分けにくい文字色は使わず、暗いテーマでも読めるようにする
class ArticleStyle : public ArticleStyler
{
public:
  ArticleStyle(const QColor &text, const QColor &background);
  Element open(const QString &tag, const QString &style,
               const QString &color, const QString &background,
               const QString &align) override;
  void close() override;

private:
  struct State {
    QColor text;
    QColor background;
    QString align; // 内側の段落に伝える行揃え。左揃えは空
    int boxes;
  };
  QVector<State> states_;
};

#endif // JP_ARTICLESTYLE_H
