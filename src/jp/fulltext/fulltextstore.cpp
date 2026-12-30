// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/fulltext/fulltextstore.h"

#include "database/transaction.h"

#include <QDebug>
#include <QSqlError>
#include <QVariant>

namespace {
const QString BodyMode = QStringLiteral("jp.bodyMode");           // feeds_ex: full なら全文
const QString FetchTime = QStringLiteral("jp.fullTextTiming");      // feeds_ex: update なら更新時
const QString BodyXPath = QStringLiteral("jp.fullTextXPath");     // feeds_ex
const QString BodyView = QStringLiteral("jp.bodyView");           // news_ex: full または feed
const QString FullText = QStringLiteral("jp.fullText");           // news_ex: 取り出した本文
const QString Full = QStringLiteral("full");
const QString Feed = QStringLiteral("feed");
const QString Update = QStringLiteral("update");

// GUIスレッドだけで使う
QHash<int, QString> &notes()
{
  static QHash<int, QString> values;
  return values;
}

bool run(QSqlQuery &q, const QString &sql, const QVariantList &values)
{
  if (!q.prepare(sql)) return false;
  for (const QVariant &value : values) q.addBindValue(value);
  return q.exec();
}

bool replaceFeedValue(QSqlQuery &q, int feedId, const QString &name, const QString &value)
{
  if (!run(q, QStringLiteral("DELETE FROM feeds_ex WHERE feedId=? AND name=?"), {feedId, name})) return false;
  return value.isEmpty() ||
      run(q, QStringLiteral("INSERT INTO feeds_ex(feedId, name, value) VALUES (?, ?, ?)"), {feedId, name, value});
}

bool replaceArticleValue(QSqlQuery &q, int newsId, const QString &name, const QString &value)
{
  if (!run(q, QStringLiteral("DELETE FROM news_ex WHERE newsId=? AND name=?"), {newsId, name})) return false;
  // 完全に削除された記事の行は作らない
  return value.isEmpty() ||
      run(q, QStringLiteral("INSERT INTO news_ex(feedId, newsId, name, value) "
                            "SELECT feedId, id, ?, ? FROM news WHERE id=? AND deleted<2"), {name, value, newsId});
}

// 抜粋で表示する記事の全文を消す。記事ごとに全文を選んだものは残す
bool removeUnused(QSqlQuery &q)
{
  return run(q, QStringLiteral(
      "DELETE FROM news_ex WHERE name=? AND NOT EXISTS(SELECT 1 FROM news n WHERE n.id=news_ex.newsId "
      "AND n.deleted<2 AND COALESCE("
      "(SELECT value FROM news_ex v WHERE v.newsId=n.id AND v.name=? LIMIT 1), "
      "(SELECT value FROM feeds_ex f WHERE f.feedId=n.feedId AND f.name=? LIMIT 1))=?)"),
      {FullText, BodyView, BodyMode, Full});
}
}

FullTextStore::FeedOptions FullTextStore::feedOptions(const QSqlDatabase &db, int feedId)
{
  FeedOptions options;
  QSqlQuery q(db);
  if (!run(q, QStringLiteral("SELECT name, value FROM feeds_ex WHERE feedId=? AND name IN (?, ?, ?)"),
           {feedId, BodyMode, FetchTime, BodyXPath})) {
    qWarning() << "Cannot read full text options:" << q.lastError();
    return options;
  }
  while (q.next()) {
    const QString name = q.value(0).toString();
    const QString value = q.value(1).toString();
    if (name == BodyMode) options.full = value == Full;
    else if (name == FetchTime) options.onUpdate = value == Update;
    else options.xpath = value;
  }
  return options;
}

bool FullTextStore::saveFeedOptions(QSqlDatabase db, int feedId, const FeedOptions &options, QString *error)
{
  return DbTransaction::run(db, "Save full text options", [&](QSqlQuery &q) {
    return replaceFeedValue(q, feedId, BodyMode, options.full ? Full : QString()) &&
        replaceFeedValue(q, feedId, FetchTime, options.onUpdate ? Update : QString()) &&
        replaceFeedValue(q, feedId, BodyXPath, options.xpath.trimmed()) &&
        (options.full || removeUnused(q));
  }, error);
}

bool FullTextStore::setFeedsFull(QSqlDatabase db, const QList<int> &feedIds, bool full, QString *error)
{
  return DbTransaction::run(db, "Save full text options", [&](QSqlQuery &q) {
    for (const int id : feedIds)
      if (!replaceFeedValue(q, id, BodyMode, full ? Full : QString())) return false;
    return full || removeUnused(q);
  }, error);
}

FullTextStore::ArticleState FullTextStore::articleState(const QSqlDatabase &db, int newsId)
{
  ArticleState state;
  QSqlQuery q(db);
  if (!run(q, QStringLiteral(
          "SELECT n.feedId, "
          "(SELECT value FROM feeds_ex WHERE feedId=n.feedId AND name=? LIMIT 1), "
          "(SELECT value FROM news_ex WHERE newsId=n.id AND name=? LIMIT 1), "
          "EXISTS(SELECT 1 FROM news_ex WHERE newsId=n.id AND name=?) "
          "FROM news n WHERE n.id=? AND n.deleted<2"), {BodyMode, BodyView, FullText, newsId})) {
    qWarning() << "Cannot read full text state:" << q.lastError();
    return state;
  }
  if (!q.next()) return state;
  state.feedId = q.value(0).toInt();
  const QString view = q.value(2).toString();
  state.full = (view.isEmpty() ? q.value(1).toString() : view) == Full;
  state.stored = q.value(3).toBool();
  return state;
}

bool FullTextStore::setArticleFull(QSqlDatabase db, int newsId, bool full)
{
  const int feedId = articleState(db, newsId).feedId;
  if (!feedId) return false;
  const QString view = feedOptions(db, feedId).full == full ? QString() : full ? Full : Feed;
  return DbTransaction::run(db, "Save article view", [&](QSqlQuery &q) {
    return replaceArticleValue(q, newsId, BodyView, view) &&
        (full || replaceArticleValue(q, newsId, FullText, {}));
  });
}

bool FullTextStore::saveText(QSqlDatabase db, int newsId, const QString &html)
{
  if (!articleState(db, newsId).full) return true;
  return DbTransaction::run(db, "Save full text", [&](QSqlQuery &q) {
    return replaceArticleValue(q, newsId, FullText, html);
  });
}

FullTextStore::FeedSource FullTextStore::feedSource(const QSqlDatabase &db, int feedId)
{
  FeedSource source;
  source.xpath = feedOptions(db, feedId).xpath;
  QSqlQuery q(db);
  if (run(q, QStringLiteral("SELECT xmlUrl, htmlUrl FROM feeds WHERE id=?"), {feedId}) && q.next()) {
    source.feedUrl = QUrl(q.value(0).toString());
    source.homepage = QUrl(q.value(1).toString());
  }
  return source;
}

QVector<FullTextStore::Article> FullTextStore::missingTexts(const QSqlDatabase &db, int feedId, int limit)
{
  QVector<Article> articles;
  const FeedOptions options = feedOptions(db, feedId);
  if (!options.full || !options.onUpdate) return articles;
  QSqlQuery q(db);
  if (!run(q, QStringLiteral(
          "SELECT id, link_href, link_alternate, title FROM news WHERE feedId=? AND new=1 AND deleted=0 "
          "AND NOT EXISTS(SELECT 1 FROM news_ex WHERE newsId=news.id AND name IN (?, ?)) "
          "ORDER BY id DESC LIMIT ?"), {feedId, FullText, BodyView, limit})) {
    qWarning() << "Cannot list articles without full text:" << q.lastError();
    return articles;
  }
  while (q.next()) {
    const QString link = q.value(1).toString();
    articles.append({q.value(0).toInt(), link.isEmpty() ? q.value(2).toString() : link, q.value(3).toString()});
  }
  return articles;
}

void FullTextStore::apply(const QSqlDatabase &db, QHash<int, QString> &bodies)
{
  if (bodies.isEmpty()) return;
  constexpr int batchSize = 256;
  const QList<int> ids = bodies.keys();
  QSqlQuery q(db);
  q.setForwardOnly(true);
  for (int offset = 0; offset < ids.size(); offset += batchSize) {
    QStringList literals;
    for (int i = offset; i < qMin(offset + batchSize, int(ids.size())); ++i)
      literals.append(QString::number(ids.at(i)));
    if (!run(q, QStringLiteral(
            "SELECT t.newsId, t.value FROM news_ex t JOIN news n ON n.id=t.newsId "
            "WHERE t.newsId IN (%1) AND t.name=? AND COALESCE("
            "(SELECT value FROM news_ex WHERE newsId=n.id AND name=? LIMIT 1), "
            "(SELECT value FROM feeds_ex WHERE feedId=n.feedId AND name=? LIMIT 1))=?")
             .arg(literals.join(QLatin1Char(','))), {FullText, BodyView, BodyMode, Full})) {
      qWarning() << "Cannot read full texts:" << q.lastError();
      break;
    }
    while (q.next()) bodies.insert(q.value(0).toInt(), q.value(1).toString());
  }
  for (auto it = notes().cbegin(); it != notes().cend(); ++it) {
    const auto body = bodies.find(it.key());
    if (body != bodies.end() && articleState(db, it.key()).full)
      *body += QStringLiteral("<p><i>%1</i></p>").arg(it.value().toHtmlEscaped());
  }
}

void FullTextStore::setNote(int newsId, const QString &text)
{
  if (text.isEmpty()) notes().remove(newsId);
  else notes().insert(newsId, text);
}

bool FullTextStore::removeOrphans(QSqlQuery &query)
{
  return removeUnused(query) && run(query, QStringLiteral(
      "DELETE FROM news_ex WHERE name=? AND newsId NOT IN (SELECT id FROM news WHERE deleted<2)"), {BodyView});
}

bool FullTextStore::removeOld(QSqlQuery &query, const QStringList &feedIds, const QDateTime &cutoff, int &count)
{
  count = 0;
  // 公開日時はUTC、受信日時は手元の時刻で保存されている。公開日時がなければ受信日時で比べる
  const QString format = QStringLiteral("yyyy-MM-ddTHH:mm:ss");
  const QString published = cutoff.toUTC().toString(format);
  const QString received = cutoff.toLocalTime().toString(format);
  for (const QString &feedId : feedIds) {
    if (!run(query, QStringLiteral(
            "DELETE FROM news_ex WHERE name=? AND newsId IN (SELECT id FROM news WHERE feedId=? "
            "AND COALESCE(starred, 0) IN (0, '') AND CASE WHEN length(published)=19 "
            "THEN published<? ELSE received<? END)"), {FullText, feedId.toInt(), published, received})) return false;
    count += query.numRowsAffected();
    query.finish();
  }
  return true;
}
