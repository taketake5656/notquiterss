// SPDX-License-Identifier: GPL-3.0-or-later
#include "feedbody.h"

#include <QRegularExpression>

namespace FeedBody {
namespace {
QString beginning(const QByteArray &data)
{
  // 先頭だけを見る。UTF-16はNULを除けばタグ名を読める
  QByteArray head = data.left(16 * 1024);
  if (head.startsWith("\xFF\xFE") || head.startsWith("\xFE\xFF")) head = head.mid(2);
  if (head.startsWith("\xEF\xBB\xBF")) head = head.mid(3);
  head.replace('\0', "");
  return QString::fromLatin1(head);
}
}

bool isFeed(const QByteArray &data)
{
  // XML宣言、処理命令、コメント、DOCTYPEを飛ばし、最初の要素で判定する
  static const QRegularExpression root(QStringLiteral(
      R"(^\s*(?:<\?.*?\?>\s*|<!--.*?-->\s*|<!DOCTYPE[^>\[]*(?:\[.*?\]\s*)?>\s*)*<([A-Za-z_][\w.-]*:)?(rss|feed|RDF)[\s>/])"),
      QRegularExpression::DotMatchesEverythingOption);
  return root.match(beginning(data)).hasMatch();
}

bool isWebPage(const QByteArray &data)
{
  static const QRegularExpression page(QStringLiteral(
      R"(^\s*(?:<\?.*?\?>\s*|<!--.*?-->\s*)*<(?:!DOCTYPE\s+html|html|head|body)[\s>])"),
      QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption);
  return page.match(beginning(data)).hasMatch();
}

QString charset(const QString &contentType)
{
  static const QRegularExpression rx(
      QStringLiteral(R"rx(;\s*charset\s*=\s*(?:"([^"]*)"|([^;\s]+)))rx"),
      QRegularExpression::CaseInsensitiveOption);
  const auto match = rx.match(contentType);
  return match.capturedStart(1) >= 0 ? match.captured(1) : match.captured(2);
}

bool sameSite(const QUrl &feed, const QUrl &target)
{
  const auto http = [](const QUrl &url) {
    return url.isValid() && !url.host().isEmpty() &&
        (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https"));
  };
  if (!http(feed) || !http(target)) return false;
  const auto host = [](const QUrl &url) {
    const QString name = url.host().toLower();
    return name.startsWith(QLatin1String("www.")) ? name.mid(4) : name;
  };
  if (host(feed) != host(target)) return false;
  if (feed.scheme() == target.scheme())
    return feed.port(-1) == target.port(-1);
  // 暗号化をやめる移動は許さない
  return feed.scheme() == QLatin1String("http") && feed.port(80) == 80 && target.port(443) == 443;
}
}
