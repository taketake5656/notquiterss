// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef BROWSERFEEDFETCHER_H
#define BROWSERFEEDFETCHER_H

#include <QDateTime>
#include <QHash>
#include <QMutex>
#include <QObject>
#include <QQueue>
#include <QSet>
#include <QTimer>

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
  struct Job { int feedId = 0; QString url; };
  struct Body { QString url; QByteArray data; QString codecName; };

  void next();
  void finish(int result, const QString &error = {}, const QByteArray &data = {},
              const QString &codecName = {});
  void received(const WebViewResponse &response);
  void removeProfile(int attemptsLeft, std::function<void(bool)> done);

  mutable QMutex mutex_;
  QHash<int, QString> modes_;         // mutex_で保護。フィードIDとURL

  QQueue<Job> queue_;
  Job current_;
  bool busy_ = false;
  bool closed_ = false;
  bool clearing_ = false;
  QHash<int, Body> prefetched_;
  QHash<int, QString> blocked_;       // 再認証を待っているフィード
  QHash<int, QDateTime> lastSuccess_;
  QWidget *host_ = nullptr;
  WebViewSession *session_ = nullptr;
  QTimer timeout_;
  QTimer idle_;
};

#endif // BROWSERFEEDFETCHER_H
