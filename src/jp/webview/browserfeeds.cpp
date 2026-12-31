// SPDX-License-Identifier: GPL-3.0-or-later
#include "browserfeeds.h"

#include "browserfeedfetcher.h"
#include "verificationdialog.h"
#include "webviewsession.h"
#include "app/mainapplication.h"
#include "articles/rendering/articleview.h"
#include "feeds/feedpropertiesdialog.h"
#include "feeds/update/requestfeed.h"
#include "mainwindow/mainwindow.h"
#include "widgets/databaseui.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <atomic>

namespace {
// 取得用のスレッドからも参照する。GUIスレッドで1度だけ作り、アプリの終了まで残す
std::atomic<BrowserFeedFetcher *> fetcher{nullptr};

QString text(const char *source) { return QCoreApplication::translate("BrowserFeeds", source); }

QUrl feedUrl(const QString &url) { return QUrl::fromEncoded(url.toUtf8()); }

void setMode(int feedId, const QString &url, bool webview)
{
  auto *instance = fetcher.load();
  if (!instance || mainApp->isClosing()) return;
  auto access = Database::tryAccess();
  if (access.owns_lock()) {
    instance->setMode(feedId, url, webview);
    return;
  }
  // 更新処理がDBを使っている間は、少し待ってからやり直す
  QTimer::singleShot(50, instance, [feedId, url, webview] { setMode(feedId, url, webview); });
}

// 登録済みのフィードを認証し、そのまま更新する
void verifyFeed(MainWindow *window, int feedId, const QString &url)
{
  QByteArray data;
  QString codecName;
  if (!BrowserFeeds::verify(window, url, data, codecName)) return;
  // 確認画面で止まっていた画像を、開いたままの記事に出す
  for (auto *view : window->findChildren<ArticleView *>()) view->retryFailedImages();
  auto access = DatabaseUi::tryAccess(window);
  if (!access.owns_lock()) return;
  auto *instance = fetcher.load();
  instance->setMode(feedId, url, true);
  access.unlock();
  // 受け取った本文を通常の更新の流れに渡し、解析と状態の更新を共用する
  instance->prefetch(feedId, url, data, codecName);
  emit window->signalGetFeed(feedId, url, QDateTime(), 0, true);
}
}

namespace BrowserFeeds {
bool available()
{
  return WebViewSession::available();
}

void attach(RequestFeed *requests, MainWindow *window)
{
  if (!available()) return;
  auto *instance = fetcher.load();
  if (!instance) {
    instance = new BrowserFeedFetcher(mainApp);
    fetcher = instance;
    QObject::connect(window, &MainWindow::quitRequested, instance, &BrowserFeedFetcher::shutdown);
    QObject::connect(window, &MainWindow::signalStopUpdate, instance, &BrowserFeedFetcher::cancelAll);
    QObject::connect(instance, &BrowserFeedFetcher::stageChanged, window, &MainWindow::setFeedProgressStage);
    QObject::connect(instance, &BrowserFeedFetcher::verificationNeeded, window,
                     [window](int feedId, const QString &url) {
      window->showVerificationNotice(
          text(QT_TRANSLATE_NOOP("BrowserFeeds", "Verification required")),
          text(QT_TRANSLATE_NOOP("BrowserFeeds", "%1 requires browser verification again. Right-click the feed and "
                                                 "choose \"Verify in Browser\".")).arg(feedUrl(url).host()),
          text(QT_TRANSLATE_NOOP("BrowserFeeds", "%1 requires browser verification again. Click here to open the "
                                                 "verification window.")).arg(feedUrl(url).host()),
          [window, feedId, url] {
        // 通知の後で、フィードを削除したか、URLや取得方法を変えたときは開かない
        auto *current = fetcher.load();
        if (current && current->accepts(feedId, url)) verifyFeed(window, feedId, url);
      });
    });
  }
  // 受け手をrequestsにして、その所有スレッドで完了を知らせる
  QObject::connect(instance, &BrowserFeedFetcher::finished, requests,
                   [requests](int result, int feedId, const QString &url, const QString &error,
                              const QByteArray &data, const QString &codecName) {
    emit requests->getUrlDone(result, feedId, url, error, data, QDateTime(), codecName);
  });
}

bool request(int feedId, const QString &url)
{
  auto *instance = fetcher.load();
  if (!instance || !instance->accepts(feedId, url)) return false;
  return QMetaObject::invokeMethod(instance, [instance, feedId, url] {
    instance->enqueue(feedId, url);
  }, Qt::QueuedConnection);
}

bool loadImage(const QUrl &url, bool challenged, QObject *owner, std::function<void(const QByteArray &)> done)
{
  auto *instance = fetcher.load();
  return instance && instance->loadImage(url, challenged, owner, std::move(done));
}

QString blockedMessage(const QString &provider)
{
  return text(QT_TRANSLATE_NOOP("BrowserFeeds",
      "%1 is blocking access to this feed until you complete browser verification.\n\n"
      "Right-click the feed and choose \"Verify in Browser\".")).arg(provider);
}

bool verify(QWidget *parent, const QString &url, QByteArray &data, QString &codecName)
{
  VerificationDialog dialog(feedUrl(url), parent);
  if (dialog.exec() != QDialog::Accepted || mainApp->isClosing()) return false;
  data = dialog.data();
  codecName = dialog.codecName();
  if (auto *instance = fetcher.load()) instance->verified(url);
  return true;
}

bool verifyNewFeed(QWidget *parent, const QString &url, QByteArray &data, QString &codecName, QString &error)
{
  if (!available()) return false;
  const auto answer = QMessageBox::question(parent,
      text(QT_TRANSLATE_NOOP("BrowserFeeds", "Verification required")),
      text(QT_TRANSLATE_NOOP("BrowserFeeds", "%1 requires browser verification.\n\n"
                                             "Open a verification window now?")).arg(feedUrl(url).host()));
  if (answer == QMessageBox::Yes && !mainApp->isClosing() && verify(parent, url, data, codecName))
    return true;
  error = text(QT_TRANSLATE_NOOP("BrowserFeeds", "The feed was not added because browser verification "
                                                 "was not completed."));
  return false;
}

void enable(int feedId, const QString &url)
{
  setMode(feedId, url, true);
}

void addMenuAction(QMenu *menu, MainWindow *window, int feedId, const QString &url)
{
  if (!fetcher.load() || feedId <= 0 || url.isEmpty()) return;
  menu->addAction(text(QT_TRANSLATE_NOOP("BrowserFeeds", "Verify in Browser...")), window, [window, feedId, url] {
    verifyFeed(window, feedId, url);
  });
  menu->addSeparator();
}

void addPropertiesOption(FeedPropertiesDialog *dialog, int feedId)
{
  auto *instance = fetcher.load();
  if (!instance || !instance->isEnabled(feedId)) return;
  auto *tabs = dialog->findChild<QTabWidget *>();
  if (!tabs) return;
  for (int i = 0; i < tabs->count(); ++i) {
    if (tabs->tabText(i) != FeedPropertiesDialog::tr("Authentication")) continue;
    auto *layout = qobject_cast<QVBoxLayout *>(tabs->widget(i)->layout());
    if (!layout) return;
    auto *option = new QCheckBox(text(QT_TRANSLATE_NOOP("BrowserFeeds",
        "Retrieve this feed with the verification browser")));
    option->setChecked(true);
    layout->insertWidget(1, option);
    QObject::connect(dialog, &QDialog::accepted, instance, [option, feedId] {
      if (!option->isChecked()) setMode(feedId, {}, false);
    });
    return;
  }
}

QWidget *createClearButton(QWidget *parent)
{
  if (!fetcher.load()) return nullptr;
  auto *row = new QWidget(parent);
  auto *layout = new QHBoxLayout(row);
  layout->setContentsMargins(0, 0, 0, 0);
  auto *button = new QPushButton(text(QT_TRANSLATE_NOOP("BrowserFeeds", "Clear verification browser data...")));
  layout->addWidget(button);
  layout->addStretch();
  QObject::connect(button, &QPushButton::clicked, button, [button] {
    if (QMessageBox::question(button->window(),
          text(QT_TRANSLATE_NOOP("BrowserFeeds", "Clear verification browser data")),
          text(QT_TRANSLATE_NOOP("BrowserFeeds", "Cookies and other data saved by the verification browser will be "
                                                 "deleted. Feeds that use it will need to be verified again.\n\n"
                                                 "Continue?"))) != QMessageBox::Yes)
      return;
    button->setEnabled(false);
    fetcher.load()->clearData([button = QPointer<QPushButton>(button)](bool removed) {
      if (!button) return;
      button->setEnabled(true);
      const QString title = text("Clear verification browser data");
      if (removed)
        QMessageBox::information(button->window(), title,
            text(QT_TRANSLATE_NOOP("BrowserFeeds", "The data has been deleted.")));
      else
        QMessageBox::warning(button->window(), title,
            text(QT_TRANSLATE_NOOP("BrowserFeeds", "Some data is still in use and could not be deleted. "
                                                   "Please try again later.")));
    });
  });
  return row;
}
}
