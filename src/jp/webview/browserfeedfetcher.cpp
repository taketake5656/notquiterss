// SPDX-License-Identifier: GPL-3.0-or-later
#include "browserfeedfetcher.h"

#include "feedbody.h"
#include "webviewsession.h"
#include "feeds/update/requestfeed.h"
#include "jp/exstore.h"

#include <QDebug>
#include <QDir>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUrl>
#include <QWidget>

#include <algorithm>
#include <utility>

namespace {
constexpr int Cancelled = -7;
constexpr int TimeoutMs = 60 * 1000;
constexpr int IdleMs = 60 * 1000;
constexpr int MinimumIntervalSeconds = 30 * 60;
const QString ModeName = QStringLiteral("jp.fetchMode");
const QString WebViewMode = QStringLiteral("webview");
}

BrowserFeedFetcher::BrowserFeedFetcher(QObject *parent)
  : QObject(parent)
{
  timeout_.setSingleShot(true);
  timeout_.setInterval(TimeoutMs);
  connect(&timeout_, &QTimer::timeout, this, [this] {
    if (session_) session_->stop();
    finish(-3, tr("Request timed out"));
  });
  idle_.setSingleShot(true);
  idle_.setInterval(IdleMs);
  connect(&idle_, &QTimer::timeout, this, &BrowserFeedFetcher::closeBrowser);
  loadModes();
}

BrowserFeedFetcher::~BrowserFeedFetcher()
{
  closeBrowser();
}

bool BrowserFeedFetcher::accepts(int feedId, const QString &url)
{
  if (feedId <= 0) return false;
  {
    QMutexLocker lock(&mutex_);
    const auto mode = modes_.constFind(feedId);
    if (mode == modes_.cend()) return false;
    if (*mode == url) return true;
  }
  // URLの変更や、削除されたIDの再利用に備えて読み直す。今回は通常の取得に任せる
  QMetaObject::invokeMethod(this, &BrowserFeedFetcher::loadModes, Qt::QueuedConnection);
  return false;
}

void BrowserFeedFetcher::loadModes()
{
  QHash<int, QString> modes;
  QSqlQuery q(QSqlDatabase::database());
  if (!q.prepare(QStringLiteral("SELECT f.id, f.xmlUrl FROM feeds f JOIN feeds_ex e ON e.feedId=f.id "
                                "WHERE e.name=? AND e.value=?"))) {
    qWarning() << "Could not read feed fetch modes:" << q.lastError().text();
    return;
  }
  q.addBindValue(ModeName);
  q.addBindValue(WebViewMode);
  if (!q.exec()) {
    qWarning() << "Could not read feed fetch modes:" << q.lastError().text();
    return;
  }
  while (q.next()) modes.insert(q.value(0).toInt(), q.value(1).toString());
  QMutexLocker lock(&mutex_);
  modes_ = modes;
}

void BrowserFeedFetcher::setMode(int feedId, const QString &url, bool webview)
{
  if (!ExStore::setFeedValue(QSqlDatabase::database(), feedId, ModeName, webview ? WebViewMode : QString()))
    return;
  blocked_.remove(feedId);
  QMutexLocker lock(&mutex_);
  if (webview) modes_.insert(feedId, url);
  else modes_.remove(feedId);
}

bool BrowserFeedFetcher::isEnabled(int feedId) const
{
  QMutexLocker lock(&mutex_);
  return modes_.contains(feedId);
}

void BrowserFeedFetcher::enqueue(int feedId, const QString &url)
{
  const Body body = prefetched_.take(feedId);
  if (!body.data.isEmpty() && body.url == url) {
    emit finished(0, feedId, url, {}, body.data, body.codecName);
    return;
  }
  // 本人の認証を待つ間と、前回の取得から間もないときは、サイトに接続しない。
  // 「中止」として終えると、直前の状態の表示がそのまま残る
  const QDateTime last = lastSuccess_.value(feedId);
  const qint64 elapsed = last.isValid() ? last.secsTo(QDateTime::currentDateTimeUtc()) : -1;
  if (closed_ || clearing_ || blocked_.value(feedId) == url ||
      (elapsed >= 0 && elapsed < MinimumIntervalSeconds)) {
    emit finished(Cancelled, feedId, url, {}, {}, {});
    return;
  }
  queue_.enqueue({feedId, url});
  next();
}

void BrowserFeedFetcher::prefetch(int feedId, const QString &url, const QByteArray &data, const QString &codecName)
{
  prefetched_.insert(feedId, {url, data, codecName});
  lastSuccess_.insert(feedId, QDateTime::currentDateTimeUtc());
}

void BrowserFeedFetcher::verified(const QString &url)
{
  for (auto it = blocked_.begin(); it != blocked_.end();) {
    if (FeedBody::sameSite(QUrl(it.value()), QUrl(url))) it = blocked_.erase(it);
    else ++it;
  }
}

void BrowserFeedFetcher::next()
{
  if (busy_ || closed_ || queue_.isEmpty()) return;
  current_ = queue_.dequeue();
  busy_ = true;
  idle_.stop();
  emit stageChanged(current_.feedId, tr("Connecting…"));

  if (!session_) {
    // 画面には出さない。大きさだけは普通の窓と同じにしておく
    host_ = new QWidget();
    host_->setAttribute(Qt::WA_NativeWindow);
    host_->resize(1000, 800);
    session_ = new WebViewSession(host_, WebViewSession::Mode::Background, this);
    connect(session_, &WebViewSession::responseReceived, this, &BrowserFeedFetcher::received);
    connect(session_, &WebViewSession::loadFailed, this, [this](const QString &error) { finish(-1, error); });
    connect(session_, &WebViewSession::sessionFailed, this, [this](const QString &error) {
      closeBrowser();
      finish(-1, error);
    });
  }
  timeout_.start();
  session_->navigate(QUrl::fromEncoded(current_.url.toUtf8()));
}

void BrowserFeedFetcher::received(const WebViewResponse &response)
{
  if (!busy_) return;
  // Cloudflare以外の確認画面は、専用のヘッダがなくHTMLのページとして届く
  const bool page = response.status == 200 && !FeedBody::isFeed(response.body) &&
      response.contentType.startsWith(QLatin1String("text/html"), Qt::CaseInsensitive);
  if (response.challenge || page) {
    // 裏では確認画面を進めない。読み込みを止め、利用者に任せる
    session_->stop();
    const Job job = current_;
    // 同じサイトのフィードが複数あっても、知らせるのは1回だけにする
    const bool first = std::none_of(blocked_.cbegin(), blocked_.cend(), [&job](const QString &url) {
      return FeedBody::sameSite(QUrl(url), QUrl(job.url));
    });
    blocked_.insert(job.feedId, job.url);
    finish(RequestFeed::BrowserVerification,
           tr("Browser verification is required again. Right-click the feed and choose \"Verify in Browser\"."));
    if (first) emit verificationNeeded(job.feedId, job.url);
  } else if (response.tooLarge) {
    finish(-6, tr("Feed exceeds the %1 MiB size limit.").arg(WebViewSession::BodyLimit / (1024 * 1024)));
  } else if (response.status == 304) {
    lastSuccess_.insert(current_.feedId, QDateTime::currentDateTimeUtc());
    finish(0);
  } else if (response.status != 200) {
    finish(-1, tr("HTTP error %1").arg(response.status));
  } else if (response.body.isEmpty()) {
    finish(-6, tr("The server returned an empty feed response."));
  } else if (!FeedBody::isFeed(response.body)) {
    finish(-6, tr("The server returned content that is not a valid RSS or Atom feed."));
  } else {
    lastSuccess_.insert(current_.feedId, QDateTime::currentDateTimeUtc());
    finish(0, {}, response.body, FeedBody::charset(response.contentType));
  }
}

void BrowserFeedFetcher::finish(int result, const QString &error, const QByteArray &data, const QString &codecName)
{
  if (!busy_) return;
  busy_ = false;
  timeout_.stop();
  const Job job = std::exchange(current_, {});
  emit finished(result, job.feedId, job.url, error, data, codecName);
  if (queue_.isEmpty()) {
    if (session_) idle_.start();
  } else {
    // 呼び出し元の処理が終わってから次に進む
    QMetaObject::invokeMethod(this, &BrowserFeedFetcher::next, Qt::QueuedConnection);
  }
}

void BrowserFeedFetcher::cancelAll()
{
  const QQueue<Job> queued = std::exchange(queue_, {});
  for (const Job &job : queued)
    emit finished(Cancelled, job.feedId, job.url, {}, {}, {});
  if (busy_) {
    if (session_) session_->stop();
    finish(Cancelled);
  }
}

void BrowserFeedFetcher::closeBrowser()
{
  idle_.stop();
  if (session_) {
    session_->disconnect(this);
    // 信号の処理中に呼ばれることがあるので、すぐには消さない
    session_->deleteLater();
    session_ = nullptr;
  }
  if (host_) {
    // sessionが先に閉じる必要がある
    host_->deleteLater();
    host_ = nullptr;
  }
}

void BrowserFeedFetcher::shutdown()
{
  if (closed_) return;
  cancelAll();
  closed_ = true;
  closeBrowser();
}

void BrowserFeedFetcher::clearData(std::function<void(bool)> done)
{
  if (clearing_) return;
  clearing_ = true;
  cancelAll();
  closeBrowser();
  lastSuccess_.clear();
  blocked_.clear();
  removeProfile(20, std::move(done));
}

void BrowserFeedFetcher::removeProfile(int attemptsLeft, std::function<void(bool)> done)
{
  // ブラウザのプロセスが終わるまで、ファイルは使用中のことがある
  QTimer::singleShot(500, this, [this, attemptsLeft, done = std::move(done)]() mutable {
    QDir profile(WebViewSession::profileDir());
    const bool removed = !profile.exists() || profile.removeRecursively();
    if (!removed && attemptsLeft > 0) {
      removeProfile(attemptsLeft - 1, std::move(done));
      return;
    }
    clearing_ = false;
    done(removed);
  });
}
