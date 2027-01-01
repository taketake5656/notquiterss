// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef BROWSERFEEDFETCHER_H
#define BROWSERFEEDFETCHER_H

#include <QDateTime>
#include <QHash>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QSet>
#include <QTimer>
#include <QUrl>

#include <functional>

class QWidget;
class WebViewSession;
struct WebViewResponse;

// 認証用ブラウザでの取得を1件ずつ進める。accepts() 以外はGUIスレッドで使う
class BrowserFeedFetcher : public QObject
{
  Q_OBJECT
public:
  explicit BrowserFeedFetcher(QObject *parent);
  ~BrowserFeedFetcher() override;

  // 対象のフィードか。どのスレッドからでも呼べる
  bool accepts(int feedId, const QString &url);
  void loadModes();
  void setMode(int feedId, const QString &url, bool webview);
  bool isEnabled(int feedId) const;

  void enqueue(int feedId, const QString &url);
  // 認証の窓で受け取った本文を、次の更新で使う
  void prefetch(int feedId, const QString &url, const QByteArray &data, const QString &codecName);
  // 同じサイトのフィードの停止を解く
  void verified(const QString &url);
  // 認証用ブラウザを使うフィードと同じサイトの画像を読み込む。引き受けたらtrueを返し、
  // ownerが残っていればdoneを1回呼ぶ。失敗したときは空の本文を渡す。
  // challengedは、通常の取得が確認画面で止められたという知らせ
  bool loadImage(const QUrl &url, bool challenged, QObject *owner,
                 std::function<void(const QByteArray &)> done);
  void cancelAll();
  void closeBrowser();
  void shutdown();
  void clearData(std::function<void(bool)> done);

signals:
  void finished(int result, int feedId, const QString &url, const QString &error,
                const QByteArray &data, const QString &codecName);
  void verificationNeeded(int feedId, const QString &url);
  void stageChanged(int feedId, const QString &stage);

private:
  struct Job {
    int feedId = 0;
    QString url;
    QPointer<QObject> owner;                       // 画像を待っている側
    std::function<void(const QByteArray &)> done;  // 画像のときだけ入る
  };
  struct Body { QString url; QByteArray data; QString codecName; };

  void next();
  void finish(int result, const QString &error = {}, const QByteArray &data = {},
              const QString &codecName = {});
  void received(const WebViewResponse &response);
  void receivedImage(const WebViewResponse &response);
  void waitForChallenge();
  void requireVerification();
  void notifyImageSite(const QUrl &site);
  void cancelImages();
  static bool contains(const QList<QUrl> &sites, const QUrl &url);
  static void removeSite(QList<QUrl> &sites, const QUrl &url);
  void removeProfiles(int attemptsLeft, std::function<void(bool)> done);

  mutable QMutex mutex_;
  QHash<int, QString> modes_;         // mutex_で保護。フィードIDとURL

  QQueue<Job> queue_;
  QQueue<Job> images_;                // 記事を開いて待っているので、フィードより先に読み込む
  QList<QUrl> imageSites_;            // 通常の取得では画像を読み込めないサイト
  QList<QUrl> blockedImageSites_;     // 画像の確認画面が時間切れになったサイト。認証か再試行の時刻まで接続しない
  QList<QUrl> notifiedImageSites_;    // 画像の認証が必要だと知らせたサイト
  Job current_;
  bool busy_ = false;
  bool waiting_ = false;              // 確認画面が終わるのを待っている
  bool closed_ = false;
  bool clearing_ = false;
  QHash<int, Body> prefetched_;
  QHash<int, QString> blocked_;       // 再認証を待っているフィード
  QHash<int, QDateTime> lastSuccess_;
  QWidget *host_ = nullptr;
  WebViewSession *session_ = nullptr;
  bool direct_ = false;               // session_がプロキシを使わない
  QTimer timeout_;
  QTimer idle_;
};

#endif // BROWSERFEEDFETCHER_H
