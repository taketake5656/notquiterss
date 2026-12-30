// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef JP_IMAGEFIT_H
#define JP_IMAGEFIT_H

#include <QSize>
#include <QSizeF>

namespace ImageFit {
// 記事のHTMLが指定した大きさの枠に収まる範囲で、実際の画像の縦横比に合わせた大きさを返す。
// 区切り線や余白用の細い画像は、引き伸ばして使うものなので指定どおりにする
QSizeF keepAspect(const QSizeF &declared, const QSize &actual);
}

#endif // JP_IMAGEFIT_H
