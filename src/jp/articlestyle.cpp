// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/articlestyle.h"

#include <QRegularExpression>
#include <QSet>
#include <QStringList>

#include <cmath>

namespace {
const int maxBoxes = 6; // 入れ子の表は表示が重いので、深いものは枠を付けない

struct Border {
  int width = -1; // 指定なし
  bool visible = false;
  QColor color;
};

QStringList tokens(const QString &value)
{
  static const QRegularExpression token(QStringLiteral("[a-z-]+\\([^)]*\\)|[^\\s]+"));
  QStringList result;
  auto it = token.globalMatch(value);
  while (it.hasNext()) result << it.next().captured();
  return result;
}

// 透明と、読み取れない値は無効な色で返す
QColor parseColor(const QString &value, const QColor &behind)
{
  static const QRegularExpression function(QStringLiteral(
      "^rgba?\\(\\s*(\\d{1,3})[\\s,]+(\\d{1,3})[\\s,]+(\\d{1,3})(?:[\\s,/]+([\\d.]+)(%?))?\\s*\\)$"));
  static const QRegularExpression hex(QStringLiteral("^#(?:[0-9a-f]{3}|[0-9a-f]{6})$"));
  static const QRegularExpression name(QStringLiteral("^[a-z]+$"));
  const auto match = function.match(value);
  if (match.hasMatch()) {
    const QColor color(qMin(255, match.captured(1).toInt()), qMin(255, match.captured(2).toInt()),
                       qMin(255, match.captured(3).toInt()));
    if (match.captured(4).isEmpty()) return color;
    const double alpha = qBound(0.0, match.captured(4).toDouble() / (match.captured(5).isEmpty() ? 1 : 100), 1.0);
    if (alpha <= 0) return {};
    const auto mix = [alpha](int front, int back) { return qRound(front * alpha + back * (1 - alpha)); };
    return QColor(mix(color.red(), behind.red()), mix(color.green(), behind.green()),
                  mix(color.blue(), behind.blue()));
  }
  if (value == QLatin1String("transparent")) return {};
  if (!hex.match(value).hasMatch() && !name.match(value).hasMatch()) return {};
  return QColor(value);
}

int parseLength(const QString &value)
{
  if (value == QLatin1String("thin")) return 1;
  if (value == QLatin1String("medium")) return 3;
  if (value == QLatin1String("thick")) return 5;
  static const QRegularExpression length(QStringLiteral("^(\\d*\\.?\\d+)(px|pt|em|rem)?$"));
  const auto match = length.match(value);
  if (!match.hasMatch()) return -1;
  const double number = match.captured(1).toDouble();
  const QString unit = match.captured(2);
  if (number > 0 && unit.isEmpty()) return -1;
  const double scale = unit == QLatin1String("pt") ? 4.0 / 3 : unit.endsWith(QLatin1String("em")) ? 16 : 1;
  return number <= 0 ? 0 : qMax(1, qRound(qMin(number * scale, 1000.0)));
}

bool isLineStyle(const QString &value)
{
  static const QSet<QString> styles = {"none", "hidden", "solid", "dotted", "dashed", "double",
                                       "groove", "ridge", "inset", "outset"};
  return styles.contains(value);
}

double luminance(const QColor &color)
{
  const auto linear = [](double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
  return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
}

bool readable(const QColor &text, const QColor &background)
{
  const double a = luminance(text), b = luminance(background);
  return (qMax(a, b) + 0.05) / (qMin(a, b) + 0.05) >= 2.0;
}

const char *const sideNames[] = {"top", "right", "bottom", "left"};

// 1～4個の値を、上、右、下、左に割り当てる
QString sideValue(const QStringList &values, int side)
{
  if (values.isEmpty()) return {};
  if (side < values.size()) return values.at(side);
  return side == 3 && values.size() > 1 ? values.at(1) : values.first();
}
}

ArticleStyle::ArticleStyle(const QColor &text, const QColor &background)
  : states_{{text, background, QString(), 0}}
{
}

ArticleStyler::Element ArticleStyle::open(const QString &tag, const QString &style,
                                          const QString &colorAttribute, const QString &backgroundAttribute,
                                          const QString &alignAttribute)
{
  State state = states_.constLast();
  QColor color = parseColor(colorAttribute.trimmed().toLower(), state.background);
  QColor background = parseColor(backgroundAttribute.trimmed().toLower(), state.background);
  Border borders[4];
  int padding[4] = {0, 0, 0, 0};
  QString align = tag == QLatin1String("center") ? QStringLiteral("center") : alignAttribute.trimmed().toLower();

  static const QRegularExpression borderName(
      QStringLiteral("^border(?:-(top|right|bottom|left))?(?:-(width|style|color))?$"));
  for (const QString &entry : style.toLower().split(QLatin1Char(';'))) {
    const int colon = entry.indexOf(QLatin1Char(':'));
    if (colon <= 0) continue;
    const QString name = entry.left(colon).trimmed();
    QString value = entry.mid(colon + 1);
    value.remove(QStringLiteral("!important"));
    const QStringList values = tokens(value.trimmed());
    if (values.isEmpty()) continue;

    if (name == QLatin1String("color")) {
      color = parseColor(values.first(), state.background);
    } else if (name == QLatin1String("background-color")) {
      background = parseColor(values.first(), state.background);
    } else if (name == QLatin1String("background")) {
      background = QColor();
      for (const QString &part : values) {
        background = parseColor(part, state.background);
        if (background.isValid()) break;
      }
    } else if (name == QLatin1String("text-align")) {
      align = values.first();
    } else if (name == QLatin1String("padding")) {
      for (int i = 0; i < 4; ++i) padding[i] = parseLength(sideValue(values, i));
    } else if (name.startsWith(QLatin1String("padding-"))) {
      for (int i = 0; i < 4; ++i)
        if (name.mid(8) == QLatin1String(sideNames[i])) padding[i] = parseLength(values.first());
    } else {
      const auto match = borderName.match(name);
      if (!match.hasMatch()) continue;
      const QString side = match.captured(1), part = match.captured(2);
      for (int i = 0; i < 4; ++i) {
        if (!side.isEmpty() && side != QLatin1String(sideNames[i])) continue;
        Border &border = borders[i];
        if (part.isEmpty()) border = Border();
        const QStringList own = part.isEmpty() ? values : QStringList(sideValue(values, i));
        for (const QString &item : own) {
          if (isLineStyle(item))
            border.visible = item != QLatin1String("none") && item != QLatin1String("hidden");
          else if (parseLength(item) >= 0)
            border.width = parseLength(item);
          else
            border.color = parseColor(item, state.background);
        }
      }
    }
  }

  // 文字が読めなくなる組み合わせは、背景、文字色の順にあきらめる
  bool paint = background.isValid() && background != state.background;
  if (paint && !(color.isValid() && readable(color, background))) {
    color = QColor();
    paint = readable(state.text, background);
  }
  if (paint) state.background = background;
  if (color.isValid() && !readable(color, state.background)) color = QColor();
  if (color.isValid()) state.text = color;

  Element element;
  if (color.isValid()) element.css += QStringLiteral("color:%1;").arg(color.name());

  QString cell;
  if (paint) cell += QStringLiteral("background-color:%1;").arg(background.name());
  bool framed = false;
  for (int i = 0; i < 4; ++i) {
    const QString side = QLatin1String(sideNames[i]);
    const Border &border = borders[i];
    const int width = !border.visible ? 0 : border.width < 0 ? 3 : qMin(border.width, 10);
    if (width > 0) {
      framed = true;
      cell += QStringLiteral("border-%1:%2px solid %3;").arg(side).arg(width)
          .arg((border.color.isValid() ? border.color : state.text).name());
    }
    if (padding[i] > 0)
      cell += QStringLiteral("padding-%1:%2px;").arg(side).arg(qMin(padding[i], 40));
  }

  static const QSet<QString> blocks = {"div", "p", "blockquote", "pre", "center", "figure",
                                       "h1", "h2", "h3", "h4", "h5", "h6"};
  // QTextDocumentは、外側の要素の行揃えを内側の段落に伝えない
  if (tag == QLatin1String("table")) {
    state.align.clear();
  } else if (!align.isEmpty()) {
    state.align = align == QLatin1String("center") || align == QLatin1String("right") ? align : QString();
  } else if (!state.align.isEmpty() && blocks.contains(tag)) {
    element.css += QStringLiteral("text-align:%1;").arg(state.align);
  }
  if (tag == QLatin1String("td") || tag == QLatin1String("th")) {
    element.css += cell;
  } else if (blocks.contains(tag)) {
    // QTextDocumentは、段落の枠と余白を表示できない。1マスの表で包む
    if ((paint || framed) && state.boxes < maxBoxes) {
      ++state.boxes;
      element.before = QStringLiteral("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"0\"><tr><td style=\"%1\">").arg(cell);
      element.after = QStringLiteral("</td></tr></table>");
    } else if (paint) {
      element.css += QStringLiteral("background-color:%1;").arg(background.name());
    }
  } else if (paint) {
    element.css += QStringLiteral("background-color:%1;").arg(background.name());
  }
  states_.append(state);
  return element;
}

void ArticleStyle::close()
{
  if (states_.size() > 1) states_.removeLast();
}
