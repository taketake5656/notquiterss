// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/duplicates/duplicateoption.h"

#include "preferences/optionspagebuilder.h"
#include "preferences/settings.h"

#include <QCheckBox>
#include <QCoreApplication>

#include <atomic>

namespace {
struct Option {
  const char *key;
  const char *checkName;
  std::atomic_bool value;

  Option(const char *settingKey, const char *name, bool defaultValue)
    : key(settingKey), checkName(name), value(Settings().value(settingKey, defaultValue).toBool()) {}

  void set(bool newValue)
  {
    value = newValue;
    Settings settings;
    settings.setValue(key, newValue);
  }
};

Option &enabledOption()
{
  static Option option("JP/groupDuplicates", "jpGroupDuplicates", true);
  return option;
}

Option &titleOption()
{
  static Option option("JP/groupDuplicatesByTitle", "jpGroupDuplicatesByTitle", false);
  return option;
}

Option &readOption()
{
  static Option option("JP/markDuplicatesRead", "jpMarkDuplicatesRead", true);
  return option;
}

QCheckBox *addCheck(OptionsPageBuilder &builder, const Option &option, const QString &text, const QString &toolTip)
{
  QCheckBox *check = nullptr;
  builder.check(check, text, toolTip, QStringLiteral("duplicate group merge dedup"));
  check->setObjectName(QLatin1String(option.checkName));
  check->setChecked(option.value);
  return check;
}
}

bool DuplicateOption::isEnabled() { return enabledOption().value; }
bool DuplicateOption::byTitle() { return titleOption().value; }
bool DuplicateOption::marksRead() { return readOption().value; }
void DuplicateOption::setEnabled(bool enabled) { enabledOption().set(enabled); }

void DuplicateOption::addOption(OptionsPageBuilder &builder)
{
  QCheckBox *enabled = addCheck(
      builder, enabledOption(),
      QCoreApplication::translate("DuplicateNews", "Group duplicate articles into one row"),
      QCoreApplication::translate("DuplicateNews", "Articles with the same link are grouped within the open list. No articles are deleted."));
  QCheckBox *title = addCheck(
      builder, titleOption(),
      QCoreApplication::translate("DuplicateNews", "Also group articles with the same title published within 72 hours"), QString());
  QCheckBox *read = addCheck(
      builder, readOption(),
      QCoreApplication::translate("DuplicateNews", "Mark duplicates as read together"),
      QCoreApplication::translate("DuplicateNews", "New articles with the same link as an article you have read are also marked as read."));
  OptionsPageBuilder::bindEnabled(enabled, {title, read});
}

bool DuplicateOption::saveOption(QWidget *page)
{
  bool changed = false;
  for (Option *option : {&enabledOption(), &titleOption(), &readOption()}) {
    const auto *check = page->findChild<QCheckBox *>(QLatin1String(option->checkName));
    if (!check || check->isChecked() == option->value) continue;
    option->set(check->isChecked());
    changed = true;
  }
  return changed;
}
