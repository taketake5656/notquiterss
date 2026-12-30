// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/jpdefaults.h"

#include "preferences/settings.h"

#include <QApplication>
#include <QFontDatabase>

namespace {
const char familyKey[] = "JP/uiFontFamily";
const char sizeKey[] = "JP/uiFontSize";

QFont systemFont()
{
  // applyUiFont() で変更する前の、OS標準のフォント
  static const QFont font = QApplication::font();
  return font;
}
}

QFont JpDefaults::defaultUiFont()
{
  return systemFont();
}

QString JpDefaults::defaultListFontFamily()
{
#ifdef Q_OS_WIN
  const QString family = QStringLiteral("Meiryo UI");
  if (QFontDatabase::families().contains(family)) return family;
#endif
  return QApplication::font().family();
}

void JpDefaults::applyUiFont()
{
  QFont font = defaultUiFont();
  Settings settings;
  const QString family = settings.value(familyKey).toString();
  const int size = settings.value(sizeKey).toInt();
  if (!family.isEmpty()) font.setFamily(family);
  if (size > 0) font.setPointSize(size);
  QApplication::setFont(font);
  // スタイルシートを使用中の部品には、再設定するまで新しいフォントが伝わらない
  if (!qApp->styleSheet().isEmpty()) qApp->setStyleSheet(qApp->styleSheet());
}

void JpDefaults::setUiFont(const QFont &font)
{
  const QFont current = QApplication::font();
  if (font.family() == current.family() && font.pointSize() == current.pointSize()) return;
  const QFont fallback = defaultUiFont();
  Settings settings;
  if (font.family() == fallback.family() && font.pointSize() == fallback.pointSize()) {
    settings.remove(familyKey);
    settings.remove(sizeKey);
  } else {
    settings.setValue(familyKey, font.family());
    settings.setValue(sizeKey, font.pointSize());
  }
  applyUiFont();
}
