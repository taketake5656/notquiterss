// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/articlestyleoption.h"

#include "preferences/optionspagebuilder.h"
#include "preferences/settings.h"

#include <QCheckBox>
#include <QCoreApplication>

#include <optional>

namespace {
const char settingKey[] = "JP/articleStyles";
const char checkName[] = "jpArticleStyles";
std::optional<bool> current;
}

bool ArticleStyleOption::isEnabled()
{
  if (!current) current = Settings().value(settingKey, true).toBool();
  return *current;
}

void ArticleStyleOption::addOption(OptionsPageBuilder &builder)
{
  QCheckBox *check = nullptr;
  builder.check(check, QCoreApplication::translate("ArticleStyle", "Show colors and borders specified by articles"),
                QCoreApplication::translate("ArticleStyle", "Text colors that are hard to read against the background are ignored."),
                QStringLiteral("style background frame css"));
  check->setObjectName(QLatin1String(checkName));
  check->setChecked(isEnabled());
}

void ArticleStyleOption::saveOption(QWidget *page)
{
  const auto *check = page->findChild<QCheckBox *>(QLatin1String(checkName));
  if (!check || check->isChecked() == isEnabled()) return;
  current = check->isChecked();
  Settings settings;
  settings.setValue(settingKey, *current);
}
