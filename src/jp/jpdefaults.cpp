// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/jpdefaults.h"

#include "preferences/settings.h"

#include <QApplication>
#include <QFontDatabase>

QString JpDefaults::defaultListFontFamily()
{
#ifdef Q_OS_WIN
  const QString family = QStringLiteral("Meiryo UI");
  if (QFontDatabase::families().contains(family)) return family;
#endif
  return QApplication::font().family();
}

void JpDefaults::migrateUiFont()
{
  const QString oldFamily = QStringLiteral("JP/uiFontFamily");
  const QString oldSize = QStringLiteral("JP/uiFontSize");
  Settings settings;
  const QString family = settings.value(oldFamily).toString();
  const int size = settings.value(oldSize).toInt();
  if (!family.isEmpty() && size > 0 && !settings.contains("InterfaceFont/family")) {
    settings.setValue("InterfaceFont/family", family);
    settings.setValue("InterfaceFont/size", size);
  }
  settings.remove(oldFamily);
  settings.remove(oldSize);
}
