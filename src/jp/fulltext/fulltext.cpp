// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/fulltext/fulltext.h"

#include "app/mainapplication.h"
#include "articles/newstabwidget.h"
#include "articles/rendering/articlecontent.h"
#include "feeds/feedpropertiesdialog.h"
#include "jp/fulltext/fulltextfetcher.h"
#include "jp/fulltext/fulltextstore.h"
#include "mainwindow/mainwindow.h"
#include "preferences/settings.h"
#include "widgets/appicon.h"
#include "widgets/databaseui.h"

#include <QAction>
#include <QComboBox>
#include <QDebug>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QGroupBox>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QSqlError>
#include <QStatusBar>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <utility>

namespace {
constexpr qint64 retryAfterMs = 5 * 60 * 1000; // 失敗した記事を、開いただけでまた取得するまでの間隔
constexpr int maxTextsPerUpdate = 50;
const char ActionName[] = "jpFullTextAct";

QString text(const char *source) { return QCoreApplication::translate("FullText", source); }

template <typename Function>
void forEachTab(MainWindow *window, const Function &function)
{
  for (int i = 0; i < window->stackedWidget_->count(); ++i) {
    auto *tab = static_cast<NewsTabWidget *>(window->stackedWidget_->widget(i));
    if (tab->supportsArticles()) function(tab);
  }
}

// 取得と保存の流れ。DBが使用中なら、空くまで保存を待つ
class Controller : public QObject
{
public:
  explicit Controller(QObject *parent)
    : QObject(parent), fetcher_(this)
  {
    connect(&fetcher_, &FullTextFetcher::finished, this,
            [this](int newsId, const QString &html, const QString &error) {
      results_.append({newsId, html, error});
      store();
    });
    timer_.setSingleShot(true);
    timer_.setInterval(200);
    connect(&timer_, &QTimer::timeout, this, [this] {
      store();
      listUpdated();
    });
  }

  bool isPending(int newsId) const { return fetcher_.isPending(newsId); }

  bool failedRecently(int newsId) const
  {
    const auto it = failures_.constFind(newsId);
    return it != failures_.cend() && !it->hasExpired(retryAfterMs);
  }

  void fetch(int newsId, const QUrl &url, const QString &title, const QString &xpath, bool urgent)
  {
    failures_.remove(newsId);
    FullTextStore::setNote(newsId, {});
    fetcher_.fetch({newsId, url, title, xpath}, urgent);
  }

  void feedUpdated(int feedId)
  {
    updated_.insert(feedId);
    if (!timer_.isActive()) timer_.start();
  }

private:
  struct Result {
    int newsId;
    QString html;
    QString error;
  };

  void store()
  {
    if (results_.isEmpty() || mainApp->isClosing()) return;
    auto access = Database::tryAccess();
    if (!access.owns_lock()) {
      timer_.start();
      return;
    }
    const QVector<Result> results = std::exchange(results_, {});
    for (const Result &result : results) {
      QString error = result.error;
      if (error.isEmpty() && !FullTextStore::saveText(QSqlDatabase::database(), result.newsId, result.html))
        error = text(QT_TRANSLATE_NOOP("FullText", "The full article could not be saved."));
      if (!error.isEmpty()) {
        failures_[result.newsId].start();
        FullTextStore::setNote(result.newsId,
            text(QT_TRANSLATE_NOOP("FullText", "The full article could not be loaded: %1")).arg(error));
      }
    }
    access.unlock();
    MainWindow *window = mainApp->mainWindow();
    if (!window) return;
    window->statusBar()->clearMessage();
    forEachTab(window, [&](NewsTabWidget *tab) {
      for (const Result &result : results) tab->reloadArticles(result.newsId);
    });
  }

  void listUpdated()
  {
    if (updated_.isEmpty() || mainApp->isClosing()) return;
    auto access = Database::tryAccess();
    if (!access.owns_lock()) {
      timer_.start();
      return;
    }
    const QSet<int> feeds = std::exchange(updated_, {});
    const QSqlDatabase db = QSqlDatabase::database();
    for (const int feedId : feeds) {
      const auto articles = FullTextStore::missingTexts(db, feedId, maxTextsPerUpdate);
      if (articles.isEmpty()) continue;
      const FullTextStore::FeedSource source = FullTextStore::feedSource(db, feedId);
      for (const auto &article : articles) {
        // 失敗した記事は、開いたときにだけ取得し直す
        if (failures_.contains(article.id)) continue;
        fetch(article.id, ArticleContent::resolveArticleUrl(source.feedUrl, source.homepage, article.link),
              article.title, source.xpath, false);
      }
    }
  }

  FullTextFetcher fetcher_;
  QTimer timer_;
  QVector<Result> results_;
  QSet<int> updated_;
  QHash<int, QElapsedTimer> failures_;
};

Controller *controller()
{
  static auto *instance = new Controller(mainApp);
  return instance;
}

int currentId(const NewsTabWidget *tab)
{
  const QModelIndex index = tab->newsView_->currentIndex();
  return index.isValid() ? tab->newsModel_->dataField(index.row(), "id").toInt() : 0;
}

void startFetch(int newsId, int feedId, const QUrl &url, const QString &title)
{
  controller()->fetch(newsId, url, title, FullTextStore::feedOptions(QSqlDatabase::database(), feedId).xpath, true);
  mainApp->mainWindow()->statusBar()->showMessage(
      text(QT_TRANSLATE_NOOP("FullText", "Loading the full article...")));
}

void toggle(MainWindow *window)
{
  NewsTabWidget *tab = window->currentNewsTab;
  const int newsId = tab && tab->supportsArticles() ? currentId(tab) : 0;
  if (!newsId) return;
  auto access = DatabaseUi::tryAccess(window);
  if (access.owns_lock()) {
    const QSqlDatabase db = QSqlDatabase::database();
    const auto state = FullTextStore::articleState(db, newsId);
    const bool full = !state.full;
    if (state.feedId && FullTextStore::setArticleFull(db, newsId, full)) {
      const int row = tab->newsView_->currentIndex().row();
      FullTextStore::setNote(newsId, {});
      if (full && !state.stored && !controller()->isPending(newsId))
        startFetch(newsId, state.feedId, tab->articleUrl(row),
                   tab->newsModel_->dataField(row, "title").toString());
    }
    access.unlock();
    forEachTab(window, [newsId](NewsTabWidget *other) { other->reloadArticles(newsId); });
  }
  FullText::updateAction(tab, true);
}

QAction *action(const MainWindow *window)
{
  return window->findChild<QAction *>(QLatin1String(ActionName), Qt::FindDirectChildrenOnly);
}

void setTexts(QAction *action)
{
  action->setText(text(QT_TRANSLATE_NOOP("FullText", "Full Article")));
  action->setToolTip(text(QT_TRANSLATE_NOOP("FullText", "Switch this article between the feed content and "
                                                        "the full text from the web page")));
}

// 配置を変えた人のツールバーにも、1度だけボタンを加える。外したあとは戻さない
void addToToolBar()
{
  Settings settings;
  const QString added = QStringLiteral("JP/fullTextButtonAdded");
  if (settings.value(added, false).toBool()) return;
  settings.setValue(added, true);
  QStringList names = AppSettings::newsToolBar.get().split(QLatin1Char(','), Qt::SkipEmptyParts);
  if (names.contains(QLatin1String(ActionName))) return;
  const int label = names.indexOf(QStringLiteral("newsLabelAction"));
  names.insert(label < 0 ? names.size() : label + 1, QLatin1String(ActionName));
  AppSettings::newsToolBar.set(names.join(QLatin1Char(',')));
}
}

void FullText::createAction(MainWindow *window)
{
  auto *created = new QAction(window);
  created->setObjectName(QLatin1String(ActionName));
  created->setIcon(AppIcon::icon(QStringLiteral(":/icons/layout-newspaper")));
  created->setCheckable(true);
  created->setEnabled(false);
  setTexts(created);
  window->addAction(created);
  QObject::connect(created, &QAction::triggered, window, [window] { toggle(window); });
  addToToolBar();
}

void FullText::addMenuAction(MainWindow *window, QMenu *menu)
{
  menu->addAction(action(window));
}

void FullText::updateAction(NewsTabWidget *tab, bool hasSelection)
{
  MainWindow *window = mainApp->mainWindow();
  QAction *button = window ? action(window) : nullptr;
  if (!button || window->currentNewsTab != tab) return;
  setTexts(button);
  const int newsId = hasSelection ? currentId(tab) : 0;
  button->setEnabled(newsId > 0);
  // DBが使用中なら前の状態を残す。次の更新で直る
  auto access = Database::tryAccess();
  if (newsId && !access.owns_lock()) return;
  button->setChecked(newsId && FullTextStore::articleState(QSqlDatabase::database(), newsId).full);
}

void FullText::articleShown(NewsTabWidget *tab, int newsId, const QUrl &url, const QString &title)
{
  auto access = Database::tryAccess();
  if (!access.owns_lock()) {
    QTimer::singleShot(200, tab, [tab, newsId, url, title] {
      if (currentId(tab) == newsId) articleShown(tab, newsId, url, title);
    });
    return;
  }
  const auto state = FullTextStore::articleState(QSqlDatabase::database(), newsId);
  if (state.full && !state.stored && !controller()->isPending(newsId) &&
      !controller()->failedRecently(newsId))
    startFetch(newsId, state.feedId, url, title);
  access.unlock();
  updateAction(tab, true);
}

void FullText::feedUpdated(int feedId)
{
  controller()->feedUpdated(feedId);
}

void FullText::addPropertiesOption(FeedPropertiesDialog *dialog, int feedId)
{
  auto *tabs = dialog->findChild<QTabWidget *>();
  if (!tabs) return;
  QVBoxLayout *layout = nullptr;
  for (int i = 0; i < tabs->count() && !layout; ++i)
    if (tabs->tabText(i) == FeedPropertiesDialog::tr("Display"))
      layout = qobject_cast<QVBoxLayout *>(tabs->widget(i)->layout());
  if (!layout) return;

  auto access = Database::tryAccess();
  if (!access.owns_lock()) return;
  const auto options = FullTextStore::feedOptions(QSqlDatabase::database(), feedId);
  access.unlock();

  auto *group = new QGroupBox(text(QT_TRANSLATE_NOOP("FullText", "Article text")));
  auto *form = new QFormLayout(group);
  auto *mode = createBulkEditor();
  mode->setCurrentIndex(options.full ? 1 : 0);
  auto *time = new QComboBox;
  time->addItems({text(QT_TRANSLATE_NOOP("FullText", "When the article is opened")),
                  text(QT_TRANSLATE_NOOP("FullText", "When the feed is updated"))});
  time->setCurrentIndex(options.onUpdate ? 1 : 0);
  auto *xpath = new QLineEdit(options.xpath);
  xpath->setPlaceholderText(text(QT_TRANSLATE_NOOP("FullText", "Automatic")));
  xpath->setToolTip(text(QT_TRANSLATE_NOOP("FullText",
      "XPath of the article text, for sites where it is not detected correctly. "
      "Example: //div[@id=\"content\"]")));
  form->addRow(text(QT_TRANSLATE_NOOP("FullText", "Show:")), mode);
  form->addRow(text(QT_TRANSLATE_NOOP("FullText", "Retrieve:")), time);
  form->addRow(text(QT_TRANSLATE_NOOP("FullText", "Location (XPath):")), xpath);
  // 本文の位置は、記事ごとに全文へ切り替えるときにも使う
  const auto enable = [mode, time] { time->setEnabled(mode->currentIndex() == 1); };
  QObject::connect(mode, QOverload<int>::of(&QComboBox::currentIndexChanged), group, enable);
  enable();
  layout->insertWidget(qMax(0, layout->count() - 1), group);

  QObject::connect(dialog, &QDialog::accepted, group, [mode, time, xpath, feedId, options] {
    FullTextStore::FeedOptions changed;
    changed.full = mode->currentIndex() == 1;
    changed.onUpdate = time->currentIndex() == 1;
    changed.xpath = xpath->text().trimmed();
    if (changed.full == options.full && changed.onUpdate == options.onUpdate && changed.xpath == options.xpath)
      return;
    MainWindow *window = mainApp->mainWindow();
    auto access = DatabaseUi::tryAccess(window);
    if (!access.owns_lock()) return;
    QString error;
    const bool saved = FullTextStore::saveFeedOptions(QSqlDatabase::database(), feedId, changed, &error);
    access.unlock();
    if (!saved) {
      QMessageBox::warning(window, window->windowTitle(), error);
      return;
    }
    // 残りのプロパティの保存が終わってから表示を直す
    QTimer::singleShot(0, window, [window] { refreshAll(window); });
  });
}

QComboBox *FullText::createBulkEditor()
{
  auto *mode = new QComboBox;
  mode->addItems({text(QT_TRANSLATE_NOOP("FullText", "Excerpt (feed content)")),
                  text(QT_TRANSLATE_NOOP("FullText", "Full text (from the web page)"))});
  return mode;
}

QString FullText::bulkActionName()
{
  return text(QT_TRANSLATE_NOOP("FullText", "Article text"));
}

void FullText::refreshAll(MainWindow *window)
{
  forEachTab(window, [](NewsTabWidget *tab) { tab->reloadArticles(); });
}

void FullText::removeOrphans(const QSqlDatabase &db)
{
  QSqlQuery q(db);
  if (!FullTextStore::removeOrphans(q)) qWarning() << "Cannot remove deleted full texts:" << q.lastError();
}
