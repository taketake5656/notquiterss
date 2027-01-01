// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef BROWSERFEEDS_H
#define BROWSERFEEDS_H

#include <QByteArray>
#include <QString>

#include <functional>

class FeedPropertiesDialog;
class MainWindow;
class QMenu;
class QObject;
class QUrl;
class QWidget;
class RequestFeed;

// 確認画面のあるフィードを、認証用ブラウザ（WebView2）で取得する機能の窓口。
// 本家のコードからは、ここにある関数だけを呼ぶ
namespace BrowserFeeds {
// 認証用ブラウザを使えるか。どのスレッドからでも呼べる
bool available();
// 取得の完了と中止を、通常の更新処理につなぐ
void attach(RequestFeed *requests, MainWindow *window);
// 対象のフィードなら引き受けてtrueを返す。完了は必ず1回だけ知らせる。
// 取得用のスレッドから呼ぶ
bool request(int feedId, const QString &url);
// 確認画面で失敗したときの説明
QString blockedMessage(const QString &provider);

// 認証用ブラウザを使うフィードと同じサイトの画像を読み込む。引き受けたらtrueを返す。
// 詳細は BrowserFeedFetcher::loadImage。GUIスレッドから呼ぶ
bool loadImage(const QUrl &url, bool challenged, QObject *owner,
               std::function<void(const QByteArray &)> done);

// 利用者に確認画面を操作してもらい、フィードの本文を受け取る
bool verify(QWidget *parent, const QString &url, QByteArray &data, QString &codecName);
// フィードの追加中に確認画面が出た場合。窓を開くかを先に尋ねる
// 認証しなかったときは、errorを追加画面に合う説明に変える
bool verifyNewFeed(QWidget *parent, const QString &url, QByteArray &data, QString &codecName,
                   QString &error);
// 以後、このフィードを認証用ブラウザで取得する
void enable(int feedId, const QString &url);

// 接続の経路を変えた後で、このサイトの認証待ちを解く
void retrySite(const QString &url);

void addMenuAction(QMenu *menu, MainWindow *window, int feedId, const QString &url);
void addPropertiesOption(FeedPropertiesDialog *dialog, int feedId);
// 設定画面に置く「データを消去」ボタン。使えない環境ではnullptr
QWidget *createClearButton(QWidget *parent);
}

#endif // BROWSERFEEDS_H
