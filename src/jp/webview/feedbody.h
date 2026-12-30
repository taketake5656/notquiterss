// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef FEEDBODY_H
#define FEEDBODY_H

#include <QByteArray>
#include <QString>
#include <QUrl>

// 認証用ブラウザが受け取った応答の判定。通信も画面も使わない
namespace FeedBody {
// RSS、Atom、RDFのいずれかで始まる本文か
bool isFeed(const QByteArray &data);
// HTMLのページで始まる本文か。閉鎖や移転でフィードの代わりに返されることがある
bool isWebPage(const QByteArray &data);
// Content-Typeの文字コード名。なければ空
QString charset(const QString &contentType);
// 同じサイトか。httpからhttpsへの変更と、www.の有無だけを許す
bool sameSite(const QUrl &feed, const QUrl &target);
}

#endif // FEEDBODY_H
