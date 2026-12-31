// SPDX-License-Identifier: GPL-3.0-or-later
#include "feedsortmenu.h"

#include "feedorder.h"
#include "app/mainapplication.h"
#include "backup/databasebackup.h"
#include "feeds/feedsmodel.h"
#include "feeds/feedsproxymodel.h"
#include "feeds/feedsview.h"
#include "mainwindow/mainwindow.h"
#include "widgets/databaseui.h"

#include <QCoreApplication>
#include <QMenu>
#include <QMessageBox>
#include <QScrollBar>

namespace {
QString text(const char *source) { return QCoreApplication::translate("FeedSort", source); }

bool confirm(MainWindow *window, int folderId)
{
  const QString question = folderId > 0
      ? text(QT_TRANSLATE_NOOP("FeedSort", "Sort the contents of the folder \"%1\" by name?"))
            .arg(window->feedsModel_->dataField(window->feedsModel_->indexById(folderId), "text").toString())
      : text(QT_TRANSLATE_NOOP("FeedSort", "Sort the top level of the feed tree by name?"));
  QMessageBox box(QMessageBox::Question, text(QT_TRANSLATE_NOOP("FeedSort", "Sort by Name")), question,
                  QMessageBox::Yes | QMessageBox::No, window);
  box.setTextFormat(Qt::PlainText);
  box.setInformativeText(text(QT_TRANSLATE_NOOP("FeedSort",
      "Folders are placed first, and their contents are not changed. The current order cannot be restored.")));
  box.setDefaultButton(QMessageBox::No);
  return box.exec() == QMessageBox::Yes;
}

void sort(MainWindow *window, int folderId)
{
  if (mainApp->isClosing() || !confirm(window, folderId) || mainApp->isClosing()) return;
  auto access = DatabaseUi::tryAccess(window);
  if (!access.owns_lock()) return;

  QString error;
  bool changed = false;
  if (FeedOrder::sortByName(window->db_, folderId, changed, error) && changed) {
    FeedsView *view = window->feedsView_;
    const int current = window->feedsModel_->idByIndex(
        window->feedsProxyModel_->mapToSource(view->currentIndex()));
    const int position = view->verticalScrollBar()->value();
    view->refresh();
    view->setCurrentIndex(window->feedsProxyModel_->mapFromSource(current));
    view->verticalScrollBar()->setValue(position);
  }
  access.unlock();

  if (!error.isEmpty())
    QMessageBox::warning(window, text(QT_TRANSLATE_NOOP("FeedSort", "Sorting failed")), error);
  else if (changed)
    DatabaseBackup::subscriptionsChanged("sort feeds");
}
}

void FeedSortMenu::addAction(QMenu *menu, MainWindow *window, int folderId)
{
  const FeedsModel *model = window->feedsModel_;
  const QModelIndex folder = folderId > 0 ? model->indexById(folderId) : QModelIndex();
  menu->addSeparator();
  QAction *action = menu->addAction(text(QT_TRANSLATE_NOOP("FeedSort", "Sort Feeds by Name...")),
                                    window, [window, folderId] { sort(window, folderId); });
  action->setEnabled(model->rowCount(folder) > 1);
  menu->addSeparator();
}
