// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/directsites/directoption.h"

#include "app/mainapplication.h"
#include "database/database.h"
#include "feeds/feedpropertiesdialog.h"
#include "jp/directsites/directsites.h"
#include "jp/webview/browserfeeds.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QDebug>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace {
QString text(const char *source) { return QCoreApplication::translate("DirectOption", source); }

QString feedUrl(int feedId)
{
  QSqlQuery q(QSqlDatabase::database());
  q.prepare(QStringLiteral("SELECT xmlUrl FROM feeds WHERE id=?"));
  q.addBindValue(feedId);
  return q.exec() && q.next() ? q.value(0).toString() : QString();
}

// changedがfalseなら、URLの変更に備えて読み直すだけにする
void apply(int feedId, bool changed, bool direct)
{
  if (mainApp->isClosing()) return;
  auto access = Database::tryAccess();
  if (!access.owns_lock()) {
    // 更新処理がDBを使っている間は、少し待ってからやり直す
    QTimer::singleShot(50, mainApp, [=] { apply(feedId, changed, direct); });
    return;
  }
  const QSqlDatabase db = QSqlDatabase::database();
  if (!changed) return DirectSites::load(db);
  if (!DirectSites::set(db, feedId, direct)) qWarning() << "Could not save the direct connection setting";
  // 前の経路での認証待ちは解き、次の更新で新しい経路を試す
  BrowserFeeds::retrySite(feedUrl(feedId));
}
}

namespace DirectOption {
void addPropertiesOption(FeedPropertiesDialog *dialog, int feedId)
{
  const QUrl url(feedUrl(feedId));
  const bool direct = DirectSites::contains(url);
  if (url.host().isEmpty() || (!direct && mainApp->networkProxy().type() == QNetworkProxy::NoProxy)) return;
  auto *tabs = dialog->findChild<QTabWidget *>();
  if (!tabs) return;
  for (int i = 0; i < tabs->count(); ++i) {
    if (tabs->tabText(i) != FeedPropertiesDialog::tr("Authentication")) continue;
    auto *layout = qobject_cast<QVBoxLayout *>(tabs->widget(i)->layout());
    if (!layout) return;
    auto *option = new QCheckBox(text(QT_TRANSLATE_NOOP("DirectOption", "Connect to this site without the proxy")));
    option->setToolTip(text(QT_TRANSLATE_NOOP("DirectOption",
        "Applies to every feed, image and article page on this site. The site will see your own IP address.")));
    option->setChecked(direct);
    layout->insertWidget(1, option);
    QObject::connect(dialog, &QDialog::accepted, mainApp, [option, feedId, direct] {
      const bool checked = option->isChecked();
      // プロパティの保存が終わってから書く
      QTimer::singleShot(0, mainApp, [=] { apply(feedId, checked != direct, checked); });
    });
    return;
  }
}
}
