// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/imageblock.h"

#include "jp/imagehosts.h"
#include "preferences/optionspagebuilder.h"
#include "preferences/settings.h"

#include <QCoreApplication>
#include <QPlainTextEdit>
#include <QPushButton>

#include <optional>

namespace {
const char hostsKey[] = "JP/blockedImageHosts";
const char editorName[] = "jpBlockedImageHosts";

// 広告の配信と表示回数の計測に使われるドメイン。
// 商品画像を記事の本文に使うサイトがあるので、楽天とAmazonは含めない
const QStringList &defaultHosts()
{
  static const QStringList hosts = {
    QStringLiteral("a8.net"),
    QStringLiteral("accesstrade.net"),
    QStringLiteral("ad.linksynergy.com"),
    QStringLiteral("doubleclick.net"),
    QStringLiteral("googlesyndication.com"),
    QStringLiteral("i.moshimo.com"),
    QStringLiteral("valuecommerce.com"),
  };
  return hosts;
}

std::optional<QStringList> current;

const QStringList &hosts()
{
  if (!current) {
    // 空の一覧は「何も止めない」という指定なので、未設定と区別する
    Settings settings;
    current = settings.contains(hostsKey)
        ? ImageHosts::parse(settings.value(hostsKey).toString()) : defaultHosts();
  }
  return *current;
}
}

bool ImageBlock::isBlocked(const QUrl &url)
{
  return ImageHosts::matches(url, hosts());
}

void ImageBlock::addOption(OptionsPageBuilder &builder)
{
  const QString title = QCoreApplication::translate("ImageBlock", "Do not load images from these domains (one per line):");
  const QString tip = QCoreApplication::translate("ImageBlock", "Subdomains are included. Use this to hide advertising images.");
  builder.label(title);
  auto *editor = new QPlainTextEdit(hosts().join(QLatin1Char('\n')));
  editor->setObjectName(QLatin1String(editorName));
  editor->setToolTip(tip);
  editor->setTabChangesFocus(true);
  editor->setFixedHeight(editor->fontMetrics().lineSpacing() * 8 + 12);
  builder.row([editor, title, tip](OptionsRowBuilder &row) {
    row.addWidget(editor, 1);
    row.registerSearch(editor, title, tip, QStringLiteral("ads advertisement block pictures"));
    QPushButton *reset = row.button(QCoreApplication::translate("ImageBlock", "Restore Defaults"));
    QObject::connect(reset, &QPushButton::clicked, editor, [editor] {
      editor->setPlainText(defaultHosts().join(QLatin1Char('\n')));
    });
  }, std::nullopt, false);
}

void ImageBlock::saveOption(QWidget *page)
{
  const auto *editor = page->findChild<QPlainTextEdit *>(QLatin1String(editorName));
  if (!editor) return;
  const QStringList selected = ImageHosts::parse(editor->toPlainText());
  if (selected == hosts()) return;
  Settings settings;
  if (selected == defaultHosts()) settings.remove(hostsKey);
  else settings.setValue(hostsKey, selected.join(QLatin1Char('\n')));
  current = selected;
}
