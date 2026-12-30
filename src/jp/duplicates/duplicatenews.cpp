// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/duplicates/duplicatenews.h"

#include "feeds/update/feedxml.h"

#include <QDateTime>
#include <QSqlError>
#include <QStringList>
#include <QUrl>
#include <QtDebug>

#include <algorithm>
#include <numeric>
#include <utility>

namespace {
constexpr qint64 titleWindowSecs = 72 * 60 * 60;
constexpr int minTitleLength = 8;

bool isTracking(const QString &parameter)
{
  const QString name = parameter.section(QLatin1Char('='), 0, 0).toLower();
  return name.startsWith(QLatin1String("utm_")) || name == QLatin1String("fbclid") ||
      name == QLatin1String("gclid");
}

QStringList keptParameters(const QString &query)
{
  QStringList kept;
  const auto parameters = query.split(QLatin1Char('&'), Qt::SkipEmptyParts);
  for (const QString &parameter : parameters)
    if (!isTracking(parameter)) kept.append(parameter);
  return kept;
}

QDateTime publishedTime(const QString &published)
{
  return QDateTime::fromString(published.left(19) + QLatin1Char('Z'), Qt::ISODate);
}

// 同じフィードが、同じURLで題名の違う記事を出しているか
bool needsTitle(const QVector<DuplicateNews::Article> &sameUrl)
{
  QHash<int, QString> titles;
  for (const auto &article : sameUrl) {
    const QString title = DuplicateNews::normalizedTitle(article.title);
    const auto first = titles.constFind(article.feedId);
    if (first == titles.constEnd()) titles.insert(article.feedId, title);
    else if (*first != title) return true;
  }
  return false;
}

// 同じURLの記事を、索引を使って調べる
bool findSameUrl(QSqlQuery &query, const QString &link, QVector<DuplicateNews::Article> &found)
{
  const QString wanted = DuplicateNews::key(link);
  if (wanted.isEmpty()) return true;
  QUrl url(link.trimmed());
  const QStringList kept = keptParameters(url.query());
  const QString base = url.toString(QUrl::RemoveScheme | QUrl::RemoveUserInfo |
                                    QUrl::RemoveQuery | QUrl::RemoveFragment);
  // 既定のポート番号などの書き方の違いは、索引の範囲から外れるため対象にしない
  for (const QString &scheme : {QStringLiteral("https:"), QStringLiteral("http:")}) {
    if (!query.prepare(QStringLiteral(
            "SELECT id, feedId, link_href, title, read FROM news WHERE link_href<>'' "
            "AND link_href>=? AND link_href<? AND instr(link_href, ?)>0 AND deleted<2"))) return false;
    query.addBindValue(scheme + base);
    query.addBindValue(scheme + base + QString::fromUcs4(U"\U0010FFFF", 1));
    query.addBindValue(kept.isEmpty() ? scheme : kept.first());
    if (!query.exec()) return false;
    while (query.next()) {
      DuplicateNews::Article article;
      article.link = query.value(2).toString();
      if (DuplicateNews::key(article.link) != wanted) continue;
      article.id = query.value(0).toInt();
      article.feedId = query.value(1).toInt();
      article.title = query.value(3).toString();
      article.unread = query.value(4).toInt() == 0;
      found.append(article);
    }
    if (query.lastError().isValid()) return false;
    query.finish();
  }
  return true;
}
}

QString DuplicateNews::key(const QString &link)
{
  const QUrl url(link.trimmed());
  const QString scheme = url.scheme();
  if (!url.isValid() || url.host().isEmpty() ||
      (scheme != QLatin1String("https") && scheme != QLatin1String("http"))) return {};
  const QString path = url.path(QUrl::FullyEncoded);
  const QString query = keptParameters(url.query(QUrl::FullyEncoded)).join(QLatin1Char('&'));
  if ((path.isEmpty() || path == QLatin1String("/")) && query.isEmpty()) return {};

  QString result = url.host().toLower();
  const int port = url.port();
  if (port != -1 && port != (scheme == QLatin1String("https") ? 443 : 80))
    result += QLatin1Char(':') + QString::number(port);
  result += path.isEmpty() ? QStringLiteral("/") : path;
  if (!query.isEmpty()) result += QLatin1Char('?') + query;
  return result;
}

QString DuplicateNews::normalizedTitle(const QString &title)
{
  const QString normalized = title.normalized(QString::NormalizationForm_KC).toCaseFolded();
  QString result;
  result.reserve(normalized.size());
  for (const QChar c : normalized)
    if (c.isLetterOrNumber() || c.isSurrogate()) result += c;
  return result.isEmpty() ? title.simplified() : result;
}

QString DuplicateNews::titleKey(const QString &title)
{
  const QString result = normalizedTitle(title);
  return result.size() < minTitleLength ? QString() : result;
}

DuplicateNews::Groups DuplicateNews::group(
    const QVector<Article> &articles, bool byTitle, const QSet<int> &preferred, int current,
    const std::function<bool(const Article &)> &isArticleLink)
{
  const int count = articles.size();
  QVector<int> parent(count);
  std::iota(parent.begin(), parent.end(), 0);
  const auto root = [&parent](int i) {
    while (parent.at(i) != i) {
      parent[i] = parent.at(parent.at(i));
      i = parent.at(i);
    }
    return i;
  };
  const auto join = [&](int a, int b) { parent[root(b)] = root(a); };

  QHash<QString, QVector<int>> byKey;
  byKey.reserve(count);
  for (int i = 0; i < count; ++i) {
    const QString url = key(articles.at(i).link);
    if (!url.isEmpty()) byKey[url].append(i);
  }
  for (const auto &same : std::as_const(byKey)) {
    if (same.size() < 2) continue;
    QVector<int> usable;
    QVector<Article> usableArticles;
    for (const int i : same) {
      if (!isArticleLink(articles.at(i))) continue;
      usable.append(i);
      usableArticles.append(articles.at(i));
    }
    const bool compareTitles = needsTitle(usableArticles);
    QHash<QString, int> firsts;
    for (const int i : std::as_const(usable)) {
      const QString title = compareTitles ? normalizedTitle(articles.at(i).title) : QString();
      const auto first = firsts.constFind(title);
      if (first == firsts.constEnd()) firsts.insert(title, i);
      else join(*first, i);
    }
  }

  if (byTitle) {
    QVector<int> order(count);
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
      return articles.at(a).published < articles.at(b).published;
    });
    // 最初の記事から72時間以内だけをまとめ、毎日同じ題名の記事がつながらないようにする
    QHash<QString, QPair<int, QDateTime>> firstByTitle;
    for (const int i : std::as_const(order)) {
      const QString title = titleKey(articles.at(i).title);
      const QDateTime time = publishedTime(articles.at(i).published);
      if (title.isEmpty() || !time.isValid()) continue;
      const auto first = firstByTitle.constFind(title);
      if (first != firstByTitle.constEnd() && first->second.secsTo(time) <= titleWindowSecs)
        join(first->first, i);
      else
        firstByTitle.insert(title, {i, time});
    }
  }

  QHash<int, QVector<int>> clusters;
  for (int i = 0; i < count; ++i) {
    const int r = root(i);
    if (r != i) clusters[r].append(i);
  }

  Groups result;
  for (auto it = clusters.begin(); it != clusters.end(); ++it) {
    QVector<int> members = it.value();
    members.append(it.key());
    // 未読を先にして、既読の行の陰に未読の記事が残らないようにする
    std::sort(members.begin(), members.end(), [&](int left, int right) {
      const Article &a = articles.at(left);
      const Article &b = articles.at(right);
      const bool preferA = preferred.contains(a.id);
      const bool preferB = preferred.contains(b.id);
      if (preferA != preferB) return preferA;
      if (a.unread != b.unread) return a.unread;
      if ((a.id == current) != (b.id == current)) return a.id == current;
      if (a.starred != b.starred) return a.starred;
      if (a.published.isEmpty() != b.published.isEmpty()) return b.published.isEmpty();
      if (a.published != b.published) return a.published < b.published;
      return a.id < b.id;
    });
    const int representative = articles.at(members.takeFirst()).id;
    auto &hidden = result.hidden[representative];
    hidden.reserve(members.size());
    for (const int i : std::as_const(members)) {
      hidden.append(articles.at(i));
      result.representative.insert(articles.at(i).id, representative);
    }
  }
  return result;
}

bool DuplicateNews::load(const QSqlDatabase &db, const QString &filter, bool byTitle,
                         const QSet<int> &preferred, int current, Groups &groups)
{
  groups = {};
  QVector<Article> articles;
  QSqlQuery q(db);
  q.setForwardOnly(true);
  QString sql = QStringLiteral("SELECT id, feedId, link_href, link_alternate, title, published, label, read, starred FROM news");
  if (!filter.isEmpty()) sql += QStringLiteral(" WHERE ") + filter;
  if (!q.exec(sql)) {
    qWarning() << "Cannot load duplicate articles:" << q.lastError();
    return false;
  }
  while (q.next()) {
    Article article;
    article.id = q.value(0).toInt();
    article.feedId = q.value(1).toInt();
    article.link = q.value(2).toString();
    if (article.link.isEmpty()) article.link = q.value(3).toString();
    article.title = q.value(4).toString();
    article.published = q.value(5).toString();
    article.label = q.value(6).toString();
    article.unread = q.value(7).toInt() == 0;
    article.starred = q.value(8).toInt() != 0;
    articles.append(article);
  }
  if (q.lastError().isValid()) return false;
  q.finish();

  QHash<int, QPair<QString, QString>> feeds;
  if (!q.exec(QStringLiteral("SELECT id, xmlUrl, htmlUrl FROM feeds"))) return false;
  while (q.next()) feeds.insert(q.value(0).toInt(), {q.value(1).toString(), q.value(2).toString()});
  q.finish();

  groups = group(articles, byTitle, preferred, current, [&feeds](const Article &article) {
    const auto feed = feeds.value(article.feedId);
    return FeedXml::isArticleLink(article.link, feed.first, feed.second);
  });
  return true;
}

bool DuplicateNews::isAlreadyRead(QSqlQuery &query, const Article &article, const QString &feedUrl,
                                  const QString &homepage)
{
  if (!FeedXml::isArticleLink(article.link, feedUrl, homepage)) return false;
  QVector<Article> found;
  if (!findSameUrl(query, article.link, found)) {
    qWarning() << "Cannot check duplicate articles:" << query.lastError();
    return false;
  }
  found.append(article);
  const bool compareTitles = needsTitle(found);
  found.removeLast();
  const QString title = normalizedTitle(article.title);
  return std::any_of(found.cbegin(), found.cend(), [&](const Article &other) {
    return !other.unread && (!compareTitles || normalizedTitle(other.title) == title);
  });
}

bool DuplicateNews::markSameRead(QSqlQuery &query, int articleId, const QString &scope)
{
  if (!query.prepare(QStringLiteral("SELECT n.link_href, f.xmlUrl, f.htmlUrl, n.title FROM news n "
                                    "JOIN feeds f ON f.id=n.feedId WHERE n.id=?"))) return false;
  query.addBindValue(articleId);
  if (!query.exec()) return false;
  if (!query.next()) return !query.lastError().isValid();
  const QString link = query.value(0).toString();
  const bool isArticle = FeedXml::isArticleLink(link, query.value(1).toString(), query.value(2).toString());
  const QString title = normalizedTitle(query.value(3).toString());
  query.finish();
  if (!isArticle) return true;

  QVector<Article> found;
  if (!findSameUrl(query, link, found)) return false;
  const bool compareTitles = needsTitle(found);
  QStringList ids;
  for (const Article &other : std::as_const(found))
    if (other.unread && (!compareTitles || normalizedTitle(other.title) == title))
      ids.append(QString::number(other.id));
  return ids.isEmpty() || query.exec(QStringLiteral(
      "UPDATE news SET new=0, read=2 WHERE id IN (%1) AND deleted=0 AND read=0 AND (%2)")
          .arg(ids.join(QLatin1Char(',')), scope));
}
