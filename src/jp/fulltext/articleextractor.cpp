// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/fulltext/articleextractor.h"

#include "network/networkpolicy.h"

#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QTextCodec>
#include <QVector>
#include <libxml/HTMLparser.h>
#include <libxml/HTMLtree.h>
#include <libxml/xpath.h>

#include <algorithm>
#include <functional>
#include <memory>

namespace {
constexpr int minBodyText = 80;      // これより短い本文は、画像があるときだけ認める
constexpr int minKnownBodyText = 200; // 名前で見つけた本文を、そのまま採用する長さ

using Document = std::unique_ptr<xmlDoc, decltype(&xmlFreeDoc)>;

QString fromXml(const xmlChar *value)
{
  return value ? QString::fromUtf8(reinterpret_cast<const char *>(value)) : QString();
}

QString attribute(const xmlNode *node, const char *name)
{
  xmlChar *value = xmlGetProp(node, BAD_CAST name);
  const QString result = fromXml(value);
  xmlFree(value);
  return result;
}

void setAttribute(xmlNode *node, const char *name, const QString &value)
{
  xmlSetProp(node, BAD_CAST name, BAD_CAST value.toUtf8().constData());
}

QString tagName(const xmlNode *node)
{
  return node->type == XML_ELEMENT_NODE ? fromXml(node->name).toLower() : QString();
}

bool isOneOf(const QString &tag, std::initializer_list<const char *> names)
{
  return std::any_of(names.begin(), names.end(), [&](const char *name) { return tag == QLatin1String(name); });
}

void visit(xmlNode *node, const std::function<bool(xmlNode *)> &enter)
{
  for (; node; node = node->next) {
    if (node->type == XML_ELEMENT_NODE && enter(node)) visit(node->children, enter);
  }
}

void remove(xmlNode *node)
{
  xmlUnlinkNode(node);
  xmlFreeNode(node);
}

int visibleLength(const QString &text)
{
  return int(std::count_if(text.cbegin(), text.cend(), [](QChar c) { return !c.isSpace(); }));
}

// 文字数。linkedには、リンクの中の文字数を足す
int textLength(const xmlNode *node, int *linked = nullptr, bool inLink = false)
{
  if (node->type == XML_TEXT_NODE || node->type == XML_CDATA_SECTION_NODE) {
    const int length = visibleLength(fromXml(node->content));
    if (linked && inLink) *linked += length;
    return length;
  }
  if (node->type != XML_ELEMENT_NODE) return 0;
  inLink = inLink || tagName(node) == QLatin1String("a");
  int length = 0;
  for (const xmlNode *child = node->children; child; child = child->next)
    length += textLength(child, linked, inLink);
  return length;
}

// リンクの一覧ではない、文章としての量
int proseLength(const xmlNode *node)
{
  int linked = 0;
  const int length = textLength(node, &linked);
  return length - 2 * linked;
}

// リンクを除いた文字数
int plainLength(const xmlNode *node)
{
  int linked = 0;
  const int length = textLength(node, &linked);
  return length - linked;
}

QStringList nameTokens(const xmlNode *node)
{
  static const QRegularExpression camelCase(QStringLiteral("([a-z0-9])([A-Z])"));
  static const QRegularExpression separators(QStringLiteral("[-_]+"));
  QString names = attribute(node, "class") + QLatin1Char(' ') + attribute(node, "id");
  names.replace(camelCase, QStringLiteral("\\1-\\2"));
  names.replace(separators, QStringLiteral("-"));
  return names.toLower().simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
}

bool matches(const xmlNode *node, const QRegularExpression &pattern)
{
  const QStringList tokens = nameTokens(node);
  return std::any_of(tokens.cbegin(), tokens.cend(), [&](const QString &token) {
    return pattern.match(token).hasMatch();
  });
}

bool isInside(const xmlNode *node, std::initializer_list<const char *> tags)
{
  for (const xmlNode *parent = node->parent; parent; parent = parent->parent)
    if (isOneOf(tagName(parent), tags)) return true;
  return false;
}

bool isHidden(const xmlNode *node)
{
  static const QRegularExpression hidden(QStringLiteral("display\\s*:\\s*none|visibility\\s*:\\s*hidden"),
                                         QRegularExpression::CaseInsensitiveOption);
  return xmlHasProp(node, BAD_CAST "hidden") || attribute(node, "style").contains(hidden);
}

// 本文ではない部品。classやidの単語で判定する
bool isUnlikely(const xmlNode *node, const QString &tag)
{
  static const QRegularExpression unlikely(QStringLiteral(
      "^(.*-)?(comments?|respond|trackbacks?|share|shares|sharing|sns|social|related|relation|relative|"
      "sidebar|breadcrumbs?|pankuzu|topicpath|pager|pagination|paging|navi|nav|navigation|gnav|menu|widgets?|"
      "ad|ads|adsense|adsbygoogle|advert[a-z]*|banner|bnr|promo[a-z]*|sponsor[a-z]*|ranking|recommend[a-z]*|"
      "recom+ends?|additional|newsletter|subscribe|follow|follow-?list|toc|outline|cookie|popup|modal|tooltip|reactions?)"
      "(-(list|lists|box|area|wrap|wrapper|container|block|section|links?|buttons?|btns?|btn|items?|inner|"
      "post|posts|article|articles|entry|entries|news|top|bottom|[0-9]+))*$"
      "|^((entry|post|article)-)?(tags|tag-(list|links|cloud)|cat-links|categories|meta|footer|foot)$"
      "|^([a-z]+-)?(entry|post|article)-(tags?|links?)$"
      "|^author-?(box|info|bio|profile)$|^(sns|share|social|adsbygoogle|related)[-a-z0-9]*$"));
  static const QSet<QString> roles = {"navigation", "complementary", "banner", "contentinfo",
                                      "search", "dialog", "menu", "menubar"};
  if (!isOneOf(tag, {"div", "section", "ul", "ol", "dl", "p", "table", "header", "span"})) return false;
  return roles.contains(attribute(node, "role").toLower()) || matches(node, unlikely);
}

// 本文によく使われる名前
bool isKnownBody(const xmlNode *node)
{
  static const QRegularExpression known(QStringLiteral(
      "^(js-|p-|c-|l-)?(entry|post|article|articles|news|single|blog|story|main|the|detail|body)-"
      "?(content|contents|body|text|txt|main|detail|honbun)(-(inner|body|text|area|wrap|main))?$"
      "|^(honbun|articlebody|blogbody|mainbody|note-common-styles-textnote-body)$"));
  return attribute(node, "itemprop").split(QLatin1Char(' ')).contains(QLatin1String("articleBody")) ||
      (isOneOf(tagName(node), {"div", "section", "article", "td"}) && matches(node, known));
}

void removeAll(xmlNode *root, const std::function<bool(const xmlNode *)> &unwanted)
{
  QVector<xmlNode *> removed;
  visit(root, [&](xmlNode *node) {
    if (!unwanted(node)) return true;
    removed.append(node);
    return false;
  });
  for (xmlNode *node : std::as_const(removed)) remove(node);
}

void removeUnlikely(xmlNode *root)
{
  removeAll(root, [](const xmlNode *node) {
    return isOneOf(tagName(node), {"script", "style", "noscript", "template", "svg", "canvas", "button", "input",
                                   "select", "textarea", "dialog", "object", "embed", "iframe", "link", "meta",
                                   "nav"});
  });
  // 1つの部品が文章の大半や本文を含むときは、名前だけで捨てない
  const int total = plainLength(root);
  const auto containsBody = [](xmlNode *node) {
    bool found = false;
    visit(node->children, [&](xmlNode *child) {
      found = found || (isKnownBody(child) && proseLength(child) >= minBodyText);
      return !found;
    });
    return found;
  };
  QVector<xmlNode *> removed;
  visit(root, [&](xmlNode *node) {
    const QString tag = tagName(node);
    if (isOneOf(tag, {"html", "body", "main", "article"})) return true;
    const bool frame = isOneOf(tag, {"aside", "footer", "form"}) ||
        (tag == QLatin1String("header") && !isInside(node, {"article", "main"}));
    if ((frame || isHidden(node) || isUnlikely(node, tag)) && plainLength(node) * 5 <= total * 2 &&
        !containsBody(node)) {
      removed.append(node);
      return false;
    }
    return true;
  });
  for (xmlNode *node : std::as_const(removed)) remove(node);
}

bool hasImage(const xmlNode *node)
{
  bool found = false;
  visit(node->children, [&](xmlNode *child) {
    found = found || tagName(child) == QLatin1String("img");
    return !found;
  });
  return found;
}

// 文字も画像もない要素は、余白になるだけなので捨てる
void removeEmpty(xmlNode *body)
{
  removeAll(body->children, [](const xmlNode *node) {
    return isOneOf(tagName(node), {"div", "section", "p", "span", "header", "figure", "ul", "ol", "h2", "h3"}) &&
        !textLength(node) && !hasImage(node);
  });
}

// 同じ文章を囲む候補のうち、最も内側のもの
xmlNode *innermost(const QVector<QPair<xmlNode *, int>> &candidates)
{
  xmlNode *best = nullptr;
  int bestLength = 0;
  for (const auto &candidate : candidates)
    if (candidate.second > bestLength) {
      best = candidate.first;
      bestLength = candidate.second;
    }
  if (!best) return nullptr;
  for (const auto &candidate : candidates) {
    if (candidate.second * 10 < bestLength * 9) continue;
    for (const xmlNode *parent = candidate.first->parent; parent; parent = parent->parent)
      if (parent == best) {
        best = candidate.first;
        break;
      }
  }
  return best;
}

xmlNode *findKnownBody(xmlNode *root)
{
  QVector<QPair<xmlNode *, int>> candidates;
  visit(root, [&](xmlNode *node) {
    if (isKnownBody(node)) candidates.append({node, proseLength(node)});
    return true;
  });
  xmlNode *best = innermost(candidates);
  return best && proseLength(best) >= minKnownBodyText ? best : nullptr;
}

int directText(const xmlNode *node)
{
  int length = 0;
  for (const xmlNode *child = node->children; child; child = child->next)
    if (child->type == XML_TEXT_NODE || isOneOf(tagName(child), {"b", "strong", "em", "i", "span", "font", "u"}))
      length += textLength(child);
  return length;
}

// 段落が集まっている場所を探す
xmlNode *findByParagraphs(xmlNode *root)
{
  QHash<xmlNode *, double> scores;
  const auto add = [&](xmlNode *node, double score) {
    if (node && node->type == XML_ELEMENT_NODE &&
        !isOneOf(tagName(node), {"html", "p", "span", "a", "li", "ul", "ol"})) scores[node] += score;
  };
  visit(root, [&](xmlNode *node) {
    const QString tag = tagName(node);
    const bool paragraph = isOneOf(tag, {"p", "pre", "blockquote"});
    if (!paragraph && !isOneOf(tag, {"div", "section", "article", "td", "main"})) return true;
    const int length = paragraph ? proseLength(node) : directText(node);
    if (length < 20) return true;
    // brだけで改行する記事では、文章を直接持つ要素そのものが本文になる
    xmlNode *container = paragraph ? node->parent : node;
    add(container, length);
    if (container && container->parent) add(container->parent, length * 0.5);
    return true;
  });

  xmlNode *best = nullptr;
  double bestScore = 0;
  for (auto it = scores.cbegin(); it != scores.cend(); ++it) {
    int linked = 0;
    const int length = qMax(1, textLength(it.key(), &linked));
    double score = it.value() * (1.0 - double(linked) / length);
    if (isOneOf(tagName(it.key()), {"article", "main"})) score *= 1.2;
    if (score > bestScore) {
      best = it.key();
      bestScore = score;
    }
  }
  if (!best) return nullptr;
  // 節ごとに分かれた本文は、まとめている要素まで広げる
  for (xmlNode *parent = best->parent; parent; parent = parent->parent) {
    if (parent->type != XML_ELEMENT_NODE || isOneOf(tagName(parent), {"html", "body"})) break;
    int linked = 0;
    const int length = qMax(1, textLength(parent, &linked));
    if (proseLength(parent) * 10 > proseLength(best) * 12 && linked * 4 < length) best = parent;
  }
  return best;
}

QVector<xmlNode *> findByXPath(xmlDoc *doc, const QString &expression)
{
  QVector<xmlNode *> result;
  std::unique_ptr<xmlXPathContext, decltype(&xmlXPathFreeContext)> context(xmlXPathNewContext(doc),
                                                                           xmlXPathFreeContext);
  if (!context) return result;
  // 利用者が書いた式の誤りを、標準エラー出力に出さない
  context->error = [](void *, auto *) {};
  std::unique_ptr<xmlXPathObject, decltype(&xmlXPathFreeObject)> found(
      xmlXPathEvalExpression(BAD_CAST expression.toUtf8().constData(), context.get()), xmlXPathFreeObject);
  if (!found || found->type != XPATH_NODESET || !found->nodesetval) return result;
  for (int i = 0; i < found->nodesetval->nodeNr; ++i) {
    xmlNode *node = found->nodesetval->nodeTab[i];
    if (node->type != XML_ELEMENT_NODE) continue;
    // 囲む要素も一致していれば、中身を二重に出さない
    const bool nested = std::any_of(result.cbegin(), result.cend(), [&](const xmlNode *outer) {
      for (const xmlNode *parent = node->parent; parent; parent = parent->parent)
        if (parent == outer) return true;
      return false;
    });
    if (!nested) result.append(node);
  }
  return result;
}

QString firstSource(const QString &srcset)
{
  return srcset.trimmed().section(QRegularExpression(QStringLiteral("[\\s,]")), 0, 0);
}

QString absolute(const QUrl &base, const QString &link)
{
  if (link.trimmed().isEmpty()) return {}; // 空のままだと、記事ページ自体のURLになる
  const QUrl url = base.resolved(QUrl(link.trimmed()));
  return NetworkPolicy::isHttpUrl(url) ? url.toString(QUrl::FullyEncoded) : QString();
}

// 相対URLを直し、表示に使わない属性を捨てる
void normalize(xmlNode *body, const QUrl &base)
{
  static const QSet<QString> kept = {"href", "src", "alt", "title", "width", "height", "colspan", "rowspan",
                                     "style", "color", "bgcolor", "align", "dir"};
  // idは、記事内のリンクから使うものだけを残す。表示では、idごとに空の行が入る
  QSet<QString> targets;
  visit(body, [&](xmlNode *node) {
    const QString link = attribute(node, "href").trimmed();
    if (link.startsWith(QLatin1Char('#'))) targets.insert(link.mid(1));
    return true;
  });
  const auto fix = [&](xmlNode *node) {
    const QString tag = tagName(node);
    if (tag == QLatin1String("img")) {
      QString source;
      for (const char *name : {"data-src", "data-lazy-src", "data-original", "data-lazy", "data-img-src"}) {
        source = absolute(base, attribute(node, name));
        if (!attribute(node, name).isEmpty() && !source.isEmpty()) break;
        source.clear();
      }
      const QString plain = attribute(node, "src");
      if (source.isEmpty() && !plain.isEmpty())
        source = plain.startsWith(QLatin1String("data:")) ? plain : absolute(base, plain);
      if (source.isEmpty() || source.startsWith(QLatin1String("data:"))) {
        for (const char *name : {"data-srcset", "data-lazy-srcset", "srcset"}) {
          const QString candidate = firstSource(attribute(node, name));
          if (!candidate.isEmpty() && !candidate.startsWith(QLatin1String("data:"))) {
            source = absolute(base, candidate);
            break;
          }
        }
      }
      setAttribute(node, "src", source);
    } else if (tag == QLatin1String("a")) {
      const QString link = attribute(node, "href").trimmed();
      if (!link.isEmpty() && !link.startsWith(QLatin1Char('#'))) {
        const QString target = absolute(base, link);
        if (!target.isEmpty()) setAttribute(node, "href", target);
      }
    }
    for (xmlAttr *item = node->properties; item;) {
      xmlAttr *next = item->next;
      const QString name = fromXml(item->name).toLower();
      const bool target = (name == QLatin1String("id") || name == QLatin1String("name")) &&
          targets.contains(attribute(node, name.toLatin1().constData()));
      if (!target && !kept.contains(name)) xmlRemoveProp(item);
      item = next;
    }
    return true;
  };
  fix(body);
  visit(body->children, fix);
}

// 記事の題名は一覧と見出しに出ているので、本文では繰り返さない
void removeTitle(xmlNode *body, const QString &title)
{
  QVector<xmlNode *> removed;
  visit(body->children, [&](xmlNode *node) {
    const QString tag = tagName(node);
    if (tag == QLatin1String("h1") ||
        (tag == QLatin1String("h2") && !title.isEmpty() && textLength(node) < 300)) {
      xmlChar *content = xmlNodeGetContent(node);
      const QString heading = fromXml(content).simplified();
      xmlFree(content);
      if (tag == QLatin1String("h1") ? removed.isEmpty() : heading == title.simplified()) removed.append(node);
      return false;
    }
    return true;
  });
  for (xmlNode *node : std::as_const(removed)) remove(node);
}

QString serialize(xmlDoc *doc, xmlNode *node)
{
  std::unique_ptr<xmlBuffer, decltype(&xmlBufferFree)> buffer(xmlBufferCreate(), xmlBufferFree);
  if (!buffer || htmlNodeDump(buffer.get(), doc, node) < 0) return {};
  return fromXml(xmlBufferContent(buffer.get()));
}

QString metaContent(xmlNode *root, const QString &property)
{
  QString result;
  visit(root, [&](xmlNode *node) {
    if (result.isEmpty() && tagName(node) == QLatin1String("meta") &&
        (attribute(node, "property") == property || attribute(node, "name") == property))
      result = attribute(node, "content");
    return result.isEmpty();
  });
  return result;
}

QUrl documentBase(xmlNode *root, const QUrl &url)
{
  QUrl result = url;
  visit(root, [&](xmlNode *node) {
    if (tagName(node) != QLatin1String("base")) return true;
    const QUrl base = url.resolved(QUrl(attribute(node, "href").trimmed()));
    if (NetworkPolicy::isHttpUrl(base)) result = base;
    return false;
  });
  return result;
}
}

QString ArticleExtractor::decode(const QByteArray &data, const QByteArray &contentType)
{
  static const QRegularExpression charset(QStringLiteral("charset\\s*=\\s*[\"']?([^\\s;\"']+)"),
                                          QRegularExpression::CaseInsensitiveOption);
  const auto match = charset.match(QString::fromLatin1(contentType));
  QTextCodec *codec = match.hasMatch() ? QTextCodec::codecForName(match.captured(1).toLatin1()) : nullptr;
  if (!codec) codec = QTextCodec::codecForHtml(data, QTextCodec::codecForName("UTF-8"));
  return codec ? codec->toUnicode(data) : QString::fromUtf8(data);
}

QString ArticleExtractor::extract(const QString &page, const Options &options)
{
  const QByteArray bytes = page.toUtf8();
  Document doc(htmlReadMemory(bytes.constData(), int(bytes.size()), nullptr, "UTF-8",
                              HTML_PARSE_NONET | HTML_PARSE_NOERROR | HTML_PARSE_NOWARNING | HTML_PARSE_RECOVER),
               xmlFreeDoc);
  xmlNode *root = doc ? xmlDocGetRootElement(doc.get()) : nullptr;
  if (!root) return {};

  const QUrl base = documentBase(root, options.url);
  const QString leadImage = absolute(base, metaContent(root, QStringLiteral("og:image")));

  QVector<xmlNode *> bodies;
  if (!options.xpath.trimmed().isEmpty()) bodies = findByXPath(doc.get(), options.xpath.trimmed());
  const bool chosen = !bodies.isEmpty();
  if (chosen) {
    for (xmlNode *body : std::as_const(bodies))
      removeAll(body->children, [](const xmlNode *node) {
        return isOneOf(tagName(node), {"script", "style", "noscript", "template"});
      });
  } else {
    removeUnlikely(root);
    xmlNode *body = findKnownBody(root);
    if (!body) body = findByParagraphs(root);
    if (!body) return {};
    bodies.append(body);
  }

  QString result;
  int length = 0;
  bool images = false;
  for (xmlNode *body : std::as_const(bodies)) {
    removeTitle(body, options.title);
    removeEmpty(body);
    normalize(body, base);
    length += textLength(body);
    images = images || tagName(body) == QLatin1String("img") || hasImage(body);
    result += serialize(doc.get(), body);
  }
  if (!chosen && length < minBodyText && !(images && length > 0)) return {};
  if (!images && !leadImage.isEmpty())
    result.prepend(QStringLiteral("<p><img src=\"%1\"></p>").arg(leadImage.toHtmlEscaped()));
  return result;
}
