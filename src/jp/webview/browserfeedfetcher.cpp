// SPDX-License-Identifier: GPL-3.0-or-later
#include "browserfeedfetcher.h"

#include "feedbody.h"
#include "webviewsession.h"
#include "feeds/update/requestfeed.h"
#include "jp/directsites/directsites.h"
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
constexpr int ChallengeWaitMs = 30 * 1000;
constexpr int ImageTimeoutMs = 20 * 1000;
constexpr int ImageRetryMs = 5 * 60 * 1000;
constexpr int IdleMs = 60 * 1000;
constexpr int MinimumIntervalSeconds = 30 * 60;
const QString ModeName = QStringLiteral("jp.fetchMode");
const QString WebViewMode = QStringLiteral("webview");

// 画像が出ない原因を後で調べるための記録。URLの問い合わせ部分は残さない
void logImageFailure(const QString &url, const QString &reason)
{
  qWarning().noquote() << "Article image not loaded:" << reason
                       << QUrl(url).toString(QUrl::RemoveQuery | QUrl::RemoveFragment | QUrl::RemoveUserInfo);
}
}

BrowserFeedFetcher::BrowserFeedFetcher(QObject *parent)
  : QObject(parent)
{
  timeout_.setSingleShot(true);
  connect(&timeout_, &QTimer::timeout, this, [this] {
    if (waiting_) return requireVerification();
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
  DirectSites::load(QSqlDatabase::database());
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
  queue_.enqueue({feedId, url, {}, {}});
  next();
}

void BrowserFeedFetcher::prefetch(int feedId, const QString &url, const QByteArray &data, const QString &codecName)
{
  prefetched_.insert(feedId, {url, data, codecName});
  lastSuccess_.insert(feedId, QDateTime::currentDateTimeUtc());
}

void BrowserFeedFetcher::verified(const QString &url)
{
  removeSite(blockedImageSites_, QUrl(url));
  removeSite(notifiedImageSites_, QUrl(url));
  for (auto it = blocked_.begin(); it != blocked_.end();) {
    if (FeedBody::sameSite(QUrl(it.value()), QUrl(url))) it = blocked_.erase(it);
    else ++it;
  }
}

bool BrowserFeedFetcher::contains(const QList<QUrl> &sites, const QUrl &url)
{
  return std::any_of(sites.cbegin(), sites.cend(),
                     [&url](const QUrl &site) { return FeedBody::sameSite(site, url); });
}

void BrowserFeedFetcher::removeSite(QList<QUrl> &sites, const QUrl &url)
{
  sites.erase(std::remove_if(sites.begin(), sites.end(), [&url](const QUrl &site) {
    return FeedBody::sameSite(site, url) || FeedBody::sameSite(url, site);
  }), sites.end());
}

bool BrowserFeedFetcher::loadImage(const QUrl &url, bool challenged, QObject *owner,
                                   std::function<void(const QByteArray &)> done)
{
  if (closed_ || clearing_ || (!challenged && !contains(imageSites_, url))) return false;
  {
    QMutexLocker lock(&mutex_);
    if (std::none_of(modes_.cbegin(), modes_.cend(), [&url](const QString &feed) {
          return FeedBody::sameSite(QUrl(feed), url);
        })) return false;
  }
  if (!contains(imageSites_, url)) imageSites_.append(url);
  images_.enqueue({0, QString::fromUtf8(url.toEncoded()), owner, std::move(done)});
  // 呼び出し元の処理が終わってから始める
  QMetaObject::invokeMethod(this, &BrowserFeedFetcher::next, Qt::QueuedConnection);
  return true;
}

void BrowserFeedFetcher::next()
{
  if (busy_ || closed_) return;
  Job job;
  while (!job.done && !images_.isEmpty()) {
    job = images_.dequeue();
    if (!job.owner) job = {}; // 別の記事に移った
    else if (contains(blockedImageSites_, QUrl(job.url))) {
      logImageFailure(job.url, QStringLiteral("waiting to retry after verification timeout"));
      job.done({});
      job = {};
    }
  }
  if (!job.done) {
    if (queue_.isEmpty()) {
      if (session_ && !idle_.isActive()) idle_.start();
      return;
    }
    job = queue_.dequeue();
  }
  current_ = job;
  busy_ = true;
  idle_.stop();
  if (!current_.done) emit stageChanged(current_.feedId, tr("Connecting…"));

  // 接続の経路が違うサイトに移るときは、ブラウザを作り直す
  const bool direct = DirectSites::contains(QUrl(current_.url));
  if (session_ && direct != direct_) closeBrowser();
  if (!session_) {
    direct_ = direct;
    // 画面には出さない。大きさだけは普通の窓と同じにしておく
    host_ = new QWidget();
    host_->setAttribute(Qt::WA_NativeWindow);
    host_->resize(1000, 800);
    session_ = new WebViewSession(host_, WebViewSession::Mode::Background, direct, this);
    connect(session_, &WebViewSession::responseReceived, this, &BrowserFeedFetcher::received);
    connect(session_, &WebViewSession::loadFailed, this, [this](const QString &error) { finish(-1, error); });
    connect(session_, &WebViewSession::sessionFailed, this, [this](const QString &error) {
      closeBrowser();
      finish(-1, error);
    });
  }
  timeout_.start(current_.done ? ImageTimeoutMs : TimeoutMs);
  session_->navigate(QUrl::fromEncoded(current_.url.toUtf8()));
}

void BrowserFeedFetcher::received(const WebViewResponse &response)
{
  if (!busy_) return;
  if (current_.done) return receivedImage(response);
  // Cloudflare以外の確認画面は、専用のヘッダがなくHTMLのページとして届く
  const bool page = response.status == 200 && !FeedBody::isFeed(response.body) &&
      response.contentType.startsWith(QLatin1String("text/html"), Qt::CaseInsensitive);
  if (response.challenge || page) {
    waitForChallenge();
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

void BrowserFeedFetcher::waitForChallenge()
{
  // 普通のブラウザと同じように、ページを開いたまま待つだけにする。操作はしない。
  // 確認が済むとページが読み直され、続きの応答が届く
  if (waiting_) return; // 確認画面が読み直されても、待ち時間は延ばさない
  waiting_ = true;
  timeout_.start(ChallengeWaitMs);
  if (!current_.done) emit stageChanged(current_.feedId, tr("Waiting for browser verification…"));
}

void BrowserFeedFetcher::requireVerification()
{
  // 操作なしでは通らなかった。読み込みを止め、利用者に任せる
  if (current_.done) {
    session_->stop();
    const QUrl site(current_.url);
    if (!contains(blockedImageSites_, site)) {
      blockedImageSites_.append(site);
      // 一時的な不調のこともあるので、しばらくしたらまた読み込めるようにする
      QTimer::singleShot(ImageRetryMs, this, [this, site] { removeSite(blockedImageSites_, site); });
      notifyImageSite(site);
    }
    finish(RequestFeed::BrowserVerification, QStringLiteral("verification timeout"));
    return;
  }
  session_->stop();
  const Job job = current_;
  // 同じサイトのフィードが複数あっても、知らせるのは1回だけにする
  const bool first = std::none_of(blocked_.cbegin(), blocked_.cend(), [&job](const QString &url) {
    return FeedBody::sameSite(QUrl(url), QUrl(job.url));
  });
  blocked_.insert(job.feedId, job.url);
  finish(RequestFeed::BrowserVerification,
         tr("Browser verification is required again. Click the warning mark, or right-click the feed and "
            "choose \"Verify in Browser\"."));
  if (first) emit verificationNeeded(job.feedId, job.url);
}

void BrowserFeedFetcher::notifyImageSite(const QUrl &site)
{
  // 5分ごとの再試行のたびには知らせない。認証か読み込みが成功するまで1回だけにする
  if (contains(notifiedImageSites_, site)) return;
  int feedId = 0;
  QString feed;
  {
    QMutexLocker lock(&mutex_);
    for (auto it = modes_.cbegin(); it != modes_.cend(); ++it) {
      if (!FeedBody::sameSite(QUrl(it.value()), site)) continue;
      feedId = it.key();
      feed = it.value();
      break;
    }
  }
  if (!feedId) return;
  notifiedImageSites_.append(site);
  emit verificationNeeded(feedId, feed);
}

void BrowserFeedFetcher::receivedImage(const WebViewResponse &response)
{
  if (response.challenge) {
    waitForChallenge();
  } else if (response.status == 200 && !response.tooLarge) {
    removeSite(notifiedImageSites_, QUrl(current_.url));
    finish(0, {}, response.body);
  } else {
    finish(-1, response.tooLarge ? QStringLiteral("too large") : QStringLiteral("HTTP %1").arg(response.status));
  }
}

void BrowserFeedFetcher::finish(int result, const QString &error, const QByteArray &data, const QString &codecName)
{
  if (!busy_) return;
  busy_ = false;
  waiting_ = false;
  timeout_.stop();
  const Job job = std::exchange(current_, {});
  if (job.done) {
    if (result != 0 && result != Cancelled) logImageFailure(job.url, error);
    if (job.owner) job.done(data);
  } else {
    if (result == 0) removeSite(blockedImageSites_, QUrl(job.url));
    emit finished(result, job.feedId, job.url, error, data, codecName);
  }
  if (queue_.isEmpty() && images_.isEmpty()) {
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
  if (busy_ && !current_.done) {
    if (session_) session_->stop();
    finish(Cancelled);
  }
}

void BrowserFeedFetcher::cancelImages()
{
  const QQueue<Job> queued = std::exchange(images_, {});
  for (const Job &job : queued)
    if (job.owner) job.done({});
  if (busy_ && current_.done) {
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
  cancelImages();
  closed_ = true;
  closeBrowser();
}

void BrowserFeedFetcher::clearData(std::function<void(bool)> done)
{
  if (clearing_) return;
  clearing_ = true;
  cancelAll();
  cancelImages();
  closeBrowser();
  lastSuccess_.clear();
  blocked_.clear();
  blockedImageSites_.clear();
  notifiedImageSites_.clear();
  removeProfiles(20, std::move(done));
}

void BrowserFeedFetcher::removeProfiles(int attemptsLeft, std::function<void(bool)> done)
{
  // ブラウザのプロセスが終わるまで、ファイルは使用中のことがある
  QTimer::singleShot(500, this, [this, attemptsLeft, done = std::move(done)]() mutable {
    bool removed = true;
    for (const bool direct : {false, true}) {
      QDir profile(WebViewSession::profileDir(direct));
      if (profile.exists() && !profile.removeRecursively()) removed = false;
    }
    if (!removed && attemptsLeft > 0) {
      removeProfiles(attemptsLeft - 1, std::move(done));
      return;
    }
    clearing_ = false;
    done(removed);
  });
}