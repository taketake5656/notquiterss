// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef JP_IMAGEHOSTS_H
#define JP_IMAGEHOSTS_H

#include <QStringList>
#include <QUrl>

// 画像を読み込まないドメインの一覧の読み取りと判定
namespace ImageHosts {
// 1行に1つのドメイン。URLを貼り付けた行はホスト名だけを使い、読めない行は捨てる
QStringList parse(const QString &text);
// 一覧のドメインと、そのサブドメインに一致するか
bool matches(const QUrl &url, const QStringList &hosts);
}

#endif // JP_IMAGEHOSTS_H
