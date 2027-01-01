// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef DIRECTSITES_H
#define DIRECTSITES_H

#include <QNetworkProxy>
#include <QSqlDatabase>
#include <QString>
#include <QUrl>

// プロキシを通さず、直接つなぐサイト。設定はフィードごとに保存し、同じホストへの通信すべてに使う。
// Qtの通信にはアプリ全体のプロキシとして効く。認証用ブラウザは contains() を見て切り替える
namespace DirectSites {
// 直接つなぐサイトか。wwwの有無は区別しない。どのスレッドからでも呼べる
bool contains(const QUrl &url);
// 保存した設定を読み直す
void load(const QSqlDatabase &db);
// 有効にすると、このフィードに保存する。無効にすると、同じサイトの全フィードから消す
bool set(const QSqlDatabase &db, int feedId, bool direct);
// アプリのプロキシ設定に、サイトごとの例外を加える。プロキシの設定が変わるたびに呼ぶ
void installProxy(const QNetworkProxy &proxy);
}

#endif // DIRECTSITES_H
