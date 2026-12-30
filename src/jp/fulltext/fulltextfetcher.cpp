// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/fulltext/fulltextfetcher.h"

#include "app/globals.h"
#include "app/mainapplication.h"
#include "feeds/update/feedhtml.h"
#include "jp/fulltext/articleextractor.h"
#include "network/networkpolicy.h"

#include <QCoreApplication>
#include <QNetworkCookieJar>
#include <QNetworkReply>

namespace {
constexpr int maxConnections = 4;
constexpr int maxRedirects = 5;
constexpr int timeoutMs = 30000;
constexpr qint64 maxPageSize = 5 * 1024 * 1024;
constexpr int maxTextSize = 1024 * 1024; // 文字数

class NoCookies : public QNetworkCookieJar
{
public:
  using QNetworkCookieJar::QNetworkCookieJar;
  bool setCookiesFromUrl(const QList<QNetworkCookie> &, const QUrl &) override { return false; }
};

QString text(const char *source) { return QCoreApplication::translate("FullText", source); }
}

FullTextFetcher::FullTextFetcher(QObject *parent)
  : QObject(parent)
{
  network_.setCookieJar(new NoCookies(&network_));
}

void FullTextFetcher::fetch(const Request &request, bool urgent)
{
  if (pending_.contains(request.newsId)) {
    if (!urgent) return;
    for (int i = 0; i < queue_.size(); ++i)
      if (queue_.at(i).newsId == request.newsId) {
        queue_.move(i, 0);
        break;
      }
    startNext();
    return;
  }
  pending_.insert(request.newsId);
  if (urgent) queue_.prepend(request);
  else queue_.append(request);
  // 完了の通知が、呼び出し元の処理の途中で届かないようにする
  QMetaObject::invokeMethod(this, &FullTextFetcher::startNext, Qt::QueuedConnection);
}

void FullTextFetcher::startNext()
{
  if (mainApp->isClosing()) return;
  for (int i = 0; i < queue_.size() && activeHosts_.size() < maxConnections;) {
    const QString host = queue_.at(i).url.host().toLower();
    if (activeHosts_.contains(host)) {
      ++i;
      continue;
    }
    const Request request = queue_.takeAt(i);
    activeHosts_.insert(host);
    if (NetworkPolicy::isHttpUrl(request.url)) get(request, host, request.url, 0);
    else complete(request, host, {}, text(QT_TRANSLATE_NOOP("FullText", "The article has no link to a web page.")));
  }
}

void FullTextFetcher::get(const Request &request, const QString &host, const QUrl &url, int redirects)
{
  QNetworkRequest page(url.adjusted(QUrl::RemoveUserInfo | QUrl::RemoveFragment));
  NetworkPolicy::suppressRedirectCredentials(page);
  page.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
  page.setTransferTimeout(timeoutMs);
  page.setRawHeader("User-Agent", globals.requestUserAgent(page.url()).toUtf8());
  page.setRawHeader("Accept", "text/html,application/xhtml+xml;q=0.9,*/*;q=0.5");
  network_.setProxy(mainApp->networkProxy());
  QNetworkReply *reply = network_.get(page);
  NetworkPolicy::limitReplySize(reply, maxPageSize);
  connect(reply, &QNetworkReply::finished, this, [this, reply, request, host, redirects] {
    reply->deleteLater();
    receive(reply, request, host, redirects);
  });
}

void FullTextFetcher::receive(QNetworkReply *reply, const Request &request, const QString &host, int redirects)
{
  const auto fail = [&](const QString &reason) { complete(request, host, {}, reason); };
  const QString verification = text(QT_TRANSLATE_NOOP("FullText", "The site requires browser verification."));

  if (NetworkPolicy::replyExceedsSizeLimit(reply, maxPageSize))
    return fail(text(QT_TRANSLATE_NOOP("FullText", "The page is too large.")));
  if (reply->rawHeader("cf-mitigated").compare("challenge", Qt::CaseInsensitive) == 0) return fail(verification);
  const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  const QByteArray contentType = reply->header(QNetworkRequest::ContentTypeHeader).toByteArray();
  const QByteArray data = reply->readAll();
  if (reply->error() != QNetworkReply::NoError) {
    if (!FeedHtml::verificationKey(QString::fromUtf8(data)).isEmpty()) return fail(verification);
    if (status >= 400)
      return fail(text(QT_TRANSLATE_NOOP("FullText", "The site returned an error (HTTP %1).")).arg(status));
    return fail(text(QT_TRANSLATE_NOOP("FullText", "The page could not be retrieved: %1")).arg(reply->errorString()));
  }

  const QUrl redirect = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
  if (!redirect.isEmpty()) {
    const QUrl target = reply->url().resolved(redirect);
    if (redirects >= maxRedirects || !NetworkPolicy::isSafeRedirect(reply->url(), target))
      return fail(text(QT_TRANSLATE_NOOP("FullText", "The page redirected to an address that cannot be opened.")));
    get(request, host, target, redirects + 1);
    return;
  }

  const QByteArray type = contentType.left(contentType.indexOf(';')).trimmed().toLower();
  if (!contentType.isEmpty() && type != "text/html" && type != "application/xhtml+xml")
    return fail(text(QT_TRANSLATE_NOOP("FullText", "The link is not a web page.")));

  const QString page = ArticleExtractor::decode(data, contentType);
  if (!FeedHtml::verificationKey(page).isEmpty()) return fail(verification);
  const QString html = ArticleExtractor::extract(page, {reply->url(), request.title, request.xpath});
  if (html.size() > maxTextSize) return fail(text(QT_TRANSLATE_NOOP("FullText", "The page is too large.")));
  if (html.isEmpty())
    return fail(text(QT_TRANSLATE_NOOP("FullText", "The article text could not be found on the page.")));
  complete(request, host, html, {});
}

void FullTextFetcher::complete(const Request &request, const QString &host, const QString &html,
                               const QString &error)
{
  activeHosts_.remove(host);
  pending_.remove(request.newsId);
  if (mainApp->isClosing()) return;
  emit finished(request.newsId, html, error);
  QMetaObject::invokeMethod(this, &FullTextFetcher::startNext, Qt::QueuedConnection);
}
