// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/imagehosts.h"

namespace {
QString hostOf(const QUrl &url)
{
  QString host = url.host(QUrl::FullyEncoded).toLower();
  if (host.endsWith(QLatin1Char('.'))) host.chop(1);
  return host;
}
}

QStringList ImageHosts::parse(const QString &text)
{
  QStringList hosts;
  const QStringList lines = text.split(QLatin1Char('\n'));
  for (const QString &line : lines) {
    QString entry = line.trimmed();
    if (entry.startsWith(QLatin1String("*."))) entry.remove(0, 2);
    if (entry.startsWith(QLatin1String("//"))) entry.prepend(QLatin1String("http:"));
    else if (!entry.contains(QLatin1String("://"))) entry.prepend(QLatin1String("http://"));
    const QString host = hostOf(QUrl(entry));
    // 「com」のような指定で、ほとんどの画像が消えるのを防ぐ
    if (host.contains(QLatin1Char('.')) && !hosts.contains(host)) hosts.append(host);
  }
  return hosts;
}

bool ImageHosts::matches(const QUrl &url, const QStringList &hosts)
{
  const QString host = hostOf(url);
  if (host.isEmpty()) return false;
  for (const QString &blocked : hosts) {
    if (host == blocked) return true;
    if (host.size() > blocked.size() && host.endsWith(blocked) &&
        host.at(host.size() - blocked.size() - 1) == QLatin1Char('.')) return true;
  }
  return false;
}
