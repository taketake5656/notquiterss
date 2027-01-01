// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/directsites/directsites.h"

#include "jp/exstore.h"

#include <QDebug>
#include <QMutex>
#include <QMutexLocker>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>

namespace {
const QString OptionName = QStringLiteral("jp.directConnection");

QMutex mutex;
QSet<QString> hosts; // mutexで保護

QString hostOf(const QUrl &url)
{
  const QString host = url.host().toLower();
  return host.startsWith(QLatin1String("www.")) ? host.mid(4) : host;
}

class ProxyFactory : public QNetworkProxyFactory
{
public:
  explicit ProxyFactory(const QNetworkProxy &proxy) : proxy_(proxy) {}
  QList<QNetworkProxy> queryProxy(const QNetworkProxyQuery &query) override
  {
    if (DirectSites::contains(query.url())) return {QNetworkProxy::NoProxy};
    if (proxy_.type() != QNetworkProxy::DefaultProxy) return {proxy_};
    QList<QNetworkProxy> proxies = systemProxyForQuery(query);
    if (proxies.isEmpty()) proxies.append(QNetworkProxy::NoProxy);
    return proxies;
  }
private:
  const QNetworkProxy proxy_;
};
}

namespace DirectSites {
bool contains(const QUrl &url)
{
  const QString host = hostOf(url);
  QMutexLocker lock(&mutex);
  return !host.isEmpty() && hosts.contains(host);
}

void load(const QSqlDatabase &db)
{
  QSqlQuery q(db);
  q.prepare(QStringLiteral("SELECT f.xmlUrl FROM feeds f JOIN feeds_ex e ON e.feedId=f.id "
                           "WHERE e.name=? AND e.value='1'"));
  q.addBindValue(OptionName);
  if (!q.exec()) {
    qWarning() << "Could not read direct connection settings:" << q.lastError().text();
    return;
  }
  QSet<QString> found;
  while (q.next()) {
    const QString host = hostOf(QUrl(q.value(0).toString()));
    if (!host.isEmpty()) found.insert(host);
  }
  QMutexLocker lock(&mutex);
  hosts = found;
}

bool set(const QSqlDatabase &db, int feedId, bool direct)
{
  bool ok = true;
  if (direct) {
    ok = ExStore::setFeedValue(db, feedId, OptionName, QStringLiteral("1"));
  } else {
    QString site;
    QList<QPair<int, QString>> feeds;
    QSqlQuery q(db);
    ok = q.exec(QStringLiteral("SELECT id, xmlUrl FROM feeds"));
    while (ok && q.next()) {
      const int id = q.value(0).toInt();
      const QString host = hostOf(QUrl(q.value(1).toString()));
      if (id == feedId) site = host;
      if (!ExStore::feedValue(db, id, OptionName).isEmpty()) feeds.append({id, host});
    }
    q.finish();
    for (const auto &feed : std::as_const(feeds))
      if (feed.first == feedId || feed.second == site)
        ok = ExStore::setFeedValue(db, feed.first, OptionName, {}) && ok;
  }
  load(db);
  return ok;
}

void installProxy(const QNetworkProxy &proxy)
{
  QNetworkProxyFactory::setApplicationProxyFactory(new ProxyFactory(proxy));
}
}
