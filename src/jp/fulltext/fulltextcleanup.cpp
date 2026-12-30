// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/fulltext/fulltextcleanup.h"

#include "jp/fulltext/fulltextstore.h"
#include "preferences/optionspagebuilder.h"
#include "preferences/settings.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QSpinBox>

#include <atomic>

namespace {
const QString EnabledKey = QStringLiteral("jpCleanUpFullText");
const QString DaysKey = QStringLiteral("jpMaxDayFullText");
constexpr int defaultDays = 90;

// 取得用のスレッドで消し、GUIスレッドで結果を出す。-1なら消していない
std::atomic_int removedCount = -1;

QString text(const char *source) { return QCoreApplication::translate("FullText", source); }
}

void FullTextCleanup::addOption(OptionsPageBuilder &builder, QWidget *page)
{
  builder.spacing(10);
  builder.grid(std::nullopt, 1, [page](OptionsGridBuilder &g) {
    QCheckBox *enabled = nullptr;
    g.check(0, 0, enabled, text(QT_TRANSLATE_NOOP("FullText", "Delete only the full text of articles older than (days):")),
            text(QT_TRANSLATE_NOOP("FullText", "The articles themselves are kept. The full text is retrieved again when "
                                               "an article is opened. Starred articles keep their full text.")));
    enabled->setObjectName(EnabledKey);
    auto *days = new QSpinBox(page);
    days->setObjectName(DaysKey);
    days->setRange(0, 9999);
    g.addWidget(0, 1, days, Qt::AlignLeft);
    OptionsPageBuilder::bindEnabled(enabled, {days});
    Settings settings("CleanUpWizard");
    enabled->setChecked(settings.value(EnabledKey, false).toBool());
    days->setValue(settings.value(DaysKey, defaultDays).toInt());
  });
}

void FullTextCleanup::saveOption(const QWidget *page, Settings &settings)
{
  const auto *enabled = page->findChild<QCheckBox *>(EnabledKey);
  const auto *days = page->findChild<QSpinBox *>(DaysKey);
  if (!enabled || !days) return;
  settings.setValue(EnabledKey, enabled->isChecked());
  settings.setValue(DaysKey, days->value());
}

bool FullTextCleanup::run(QSqlQuery &query, Settings &settings, const QStringList &feedIds, bool isShutdown)
{
  removedCount = -1;
  if (!FullTextStore::removeOrphans(query)) return false;
  if (isShutdown || !settings.value(EnabledKey, false).toBool()) return true;
  int count = 0;
  const int days = qMax(0, settings.value(DaysKey, defaultDays).toInt());
  if (!FullTextStore::removeOld(query, feedIds, QDateTime::currentDateTimeUtc().addDays(-days), count)) return false;
  removedCount = count;
  return true;
}

QString FullTextCleanup::takeResult()
{
  const int count = removedCount.exchange(-1);
  if (count < 0) return {};
  return QLatin1Char('\n') +
      text(QT_TRANSLATE_NOOP("FullText", "Deleted the full text of %1 articles")).arg(count);
}
