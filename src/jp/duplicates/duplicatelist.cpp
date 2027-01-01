// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/duplicates/duplicatelist.h"

#include "app/mainapplication.h"
#include "articles/cleanup/newsretention.h"
#include "articles/newstabwidget.h"
#include "feeds/update/feeddate.h"
#include "jp/duplicates/duplicateoption.h"
#include "mainwindow/mainwindow.h"
#include "widgets/databaseui.h"
#include "widgets/delegatewithoutfocus.h"

#include <QCoreApplication>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>

#include <algorithm>
#include <utility>

namespace {
// 題名の右端に「他2件」を描く
class BadgeDelegate final : public DelegateWithoutFocus
{
public:
  BadgeDelegate(int titleColumn, QObject *parent)
    : DelegateWithoutFocus(parent), titleColumn_(titleColumn) {}

  QRect badgeRect(const QRect &cell, const QFont &font, const QModelIndex &index) const
  {
    const int count = hiddenCount(index);
    if (!count) return {};
    const QFontMetrics metrics(badgeFont(font));
    const int width = metrics.horizontalAdvance(text(count)) + 2 * padding;
    if (width + 4 * margin > cell.width()) return {};
    const int height = qMin(metrics.height() + 2, cell.height() - 2);
    const bool rightToLeft = index.data(Qt::TextAlignmentRole).toInt() & Qt::AlignRight;
    const int x = rightToLeft ? cell.left() + margin : cell.right() - margin - width + 1;
    return QRect(x, cell.top() + (cell.height() - height) / 2, width, height);
  }

  void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
  {
    DelegateWithoutFocus::paint(painter, option, index);
    const QRect badge = badgeRect(option.rect, option.font, index);
    if (badge.isEmpty()) return;

    QStyleOptionViewItem styled = option;
    initStyleOption(&styled, index);
    const QPalette::ColorGroup group = !(option.state & QStyle::State_Enabled) ? QPalette::Disabled
        : option.state & QStyle::State_Active ? QPalette::Active : QPalette::Inactive;
    const QColor color = styled.palette.color(
        group, option.state & QStyle::State_Selected ? QPalette::HighlightedText : QPalette::Text);
    QColor border = color;
    border.setAlpha(110);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(border);
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(QRectF(badge).adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
    painter->setPen(color);
    painter->setFont(badgeFont(option.font));
    painter->drawText(badge, Qt::AlignCenter, text(hiddenCount(index)));
    painter->restore();
  }

protected:
  void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override
  {
    const QFont viewFont = option->font;
    DelegateWithoutFocus::initStyleOption(option, index);
    const QRect badge = badgeRect(option->rect, viewFont, index);
    if (badge.isEmpty()) return;
    option->text = option->fontMetrics.elidedText(
        option->text, Qt::ElideRight, option->rect.width() - badge.width() - 4 * margin);
  }

private:
  static constexpr int margin = 4;
  static constexpr int padding = 5;

  int hiddenCount(const QModelIndex &index) const
  {
    return index.column() == titleColumn_ ? index.data(DuplicateGroups::CountRole).toInt() : 0;
  }

  static QFont badgeFont(QFont font)
  {
    font.setBold(false);
    return font;
  }

  static QString text(int count)
  {
    return QCoreApplication::translate("DuplicateNews", "+%1 more").arg(count);
  }

  int titleColumn_;
};

int currentId(const NewsTabWidget *tab)
{
  return tab->newsModel_->dataField(tab->newsView_->currentIndex().row(), QStringLiteral("id")).toInt();
}

QModelIndex titleIndex(const NewsTabWidget *tab, int id)
{
  NewsModel *model = tab->newsModel_;
  const auto found = model->match(model->index(0, model->fieldIndex(QStringLiteral("id"))), Qt::EditRole, id,
                                  1, Qt::MatchExactly);
  return found.isEmpty() ? QModelIndex()
                         : model->index(found.first().row(), model->fieldIndex(QStringLiteral("title")));
}

void openArticle(NewsTabWidget *tab, int id)
{
  auto access = DatabaseUi::tryAccess(tab);
  if (!access.owns_lock()) return;
  tab->newsModel_->duplicates_.prefer(id);
  tab->newsModel_->select();
  const QModelIndex index = titleIndex(tab, id);
  if (!index.isValid()) return;
  tab->newsView_->selectionModel()->setCurrentIndex(
      index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
  tab->newsView_->setFocus();
  tab->slotNewsViewSelected(index, true);
}

void showMenu(NewsTabWidget *tab, int representative, const QPoint &position)
{
  struct Entry { int id; int feedId; QString title; QString published; QDateTime time; bool unread; };
  QVector<Entry> entries;
  {
    auto access = DatabaseUi::tryAccess(tab);
    if (!access.owns_lock()) return;
    QStringList ids{QString::number(representative)};
    for (const int id : tab->newsModel_->duplicates_.hiddenIds(representative)) ids.append(QString::number(id));
    QSqlQuery q(tab->newsModel_->database());
    q.setForwardOnly(true);
    if (!q.exec(QStringLiteral("SELECT id, feedId, title, published, received, read FROM news "
                               "WHERE id IN (%1) ORDER BY published, id").arg(ids.join(QLatin1Char(','))))) {
      qWarning() << "Cannot list duplicate articles:" << q.lastError();
      return;
    }
    while (q.next()) {
      entries.append({q.value(0).toInt(), q.value(1).toInt(), q.value(2).toString(), q.value(3).toString(),
                      FeedDate::articleLocalTime(q.value(3).toString(), q.value(4).toString()),
                      q.value(5).toInt() == 0});
    }
  }

  FeedsModel *feeds = mainApp->mainWindow()->feedsModel_;
  const NewsModel *model = tab->newsModel_;
  QMenu menu(tab);
  const QFontMetrics metrics(menu.font());
  for (const Entry &entry : std::as_const(entries)) {
    const QModelIndex feed = feeds->indexById(entry.feedId);
    const QString feedName = metrics.elidedText(feeds->dataField(feed, "text").toString(), Qt::ElideRight, 160);
    const QString title = entry.title.isEmpty() ? NewsModel::tr("(no title)") : entry.title.simplified();
    QString text = feedName + QStringLiteral("   ") +
        FeedDate::display(entry.time, FeedDate::Display::Both, model->formatDate_, model->formatTime_) + QStringLiteral("   ") +
        metrics.elidedText(title, Qt::ElideRight, 420);
    QAction *action = menu.addAction(feeds->feedIcon(feed), text.replace(QLatin1Char('&'), QLatin1String("&&")));
    action->setData(entry.id);
    QFont font = menu.font();
    font.setBold(entry.unread);
    action->setFont(font);
    if (entry.id == representative) menu.setActiveAction(action);
  }
  const QPointer<NewsTabWidget> guard(tab);
  const QAction *chosen = menu.exec(position);
  if (chosen && guard && !mainApp->isClosing()) openArticle(tab, chosen->data().toInt());
}

// 件数を押したら一覧を開く。行の選択や既読の状態は変えない
class BadgeClickFilter final : public QObject
{
public:
  BadgeClickFilter(NewsTabWidget *tab, const BadgeDelegate *delegate)
    : QObject(tab), tab_(tab), delegate_(delegate) {}

protected:
  bool eventFilter(QObject *watched, QEvent *event) override
  {
    const auto *mouse = static_cast<QMouseEvent *>(event);
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick: {
      pressedId_ = 0;
      if (mouse->button() != Qt::LeftButton || mouse->modifiers() != Qt::NoModifier) return false;
      const NewsView *view = tab_->newsView_;
      const QModelIndex index = view->indexAt(mouse->pos());
      if (!index.isValid()) return false;
      const QRect badge = delegate_->badgeRect(view->visualRect(index), view->font(), index);
      if (!badge.contains(mouse->pos())) return false;
      pressedId_ = tab_->newsModel_->dataField(index.row(), QStringLiteral("id")).toInt();
      position_ = view->viewport()->mapToGlobal(badge.bottomLeft());
      return true;
    }
    case QEvent::MouseButtonRelease:
      if (!pressedId_) return false;
      // 一覧の読み込み直しが、マウスの処理の途中で起きないようにする
      QMetaObject::invokeMethod(tab_, [tab = tab_, id = pressedId_, position = position_] {
        showMenu(tab, id, position);
      }, Qt::QueuedConnection);
      pressedId_ = 0;
      return true;
    default:
      return QObject::eventFilter(watched, event);
    }
  }

private:
  NewsTabWidget *tab_;
  const BadgeDelegate *delegate_;
  int pressedId_ = 0;
  QPoint position_;
};
}

void DuplicateList::attach(NewsTabWidget *tab)
{
  // 削除済みの一覧は1件ずつ戻せるようにし、件数を出せない新聞形式ではまとめない
  tab->newsModel_->duplicates_.allowed = [tab] {
    const MainWindow *window = mainApp->mainWindow();
    return tab->type_ != NewsTabWidget::TabTypeDel && window && window->newsLayout_ != 1;
  };
  auto *delegate = new BadgeDelegate(tab->newsModel_->fieldIndex(QStringLiteral("title")), tab->newsView_);
  tab->newsView_->setItemDelegate(delegate);
  tab->newsView_->viewport()->installEventFilter(new BadgeClickFilter(tab, delegate));
}

void DuplicateList::refresh(NewsTabWidget *tab)
{
  if (!tab->supportsArticles() || !tab->newsModel_->query().isActive()) return;
  const int id = currentId(tab);
  tab->newsModel_->select();
  if (id > 0) tab->newsView_->setCurrentIndex(titleIndex(tab, id));
}

void DuplicateList::refreshAll(MainWindow *window)
{
  for (int i = 0; i < window->stackedWidget_->count(); ++i)
    refresh(static_cast<NewsTabWidget *>(window->stackedWidget_->widget(i)));
}

void DuplicateList::addViewMenuAction(MainWindow *window, QMenu *menu)
{
  QAction *action = menu->addAction(QString());
  action->setObjectName(QStringLiteral("jpGroupDuplicatesAct"));
  action->setCheckable(true);
  // 言語と設定の変更を、開くたびに反映する
  QObject::connect(menu, &QMenu::aboutToShow, action, [action, window] {
    action->setText(QCoreApplication::translate("DuplicateNews", "Group &Duplicate Articles"));
    action->setChecked(DuplicateOption::isEnabled());
    action->setEnabled(window->newsLayout_ != 1);
  });
  QObject::connect(action, &QAction::triggered, window, [window](bool checked) {
    auto access = DatabaseUi::tryAccess(window);
    if (!access.owns_lock()) return;
    DuplicateOption::setEnabled(checked);
    refreshAll(window);
  });
}

void DuplicateList::addContextMenuAction(NewsTabWidget *tab, QMenu &menu)
{
  const int id = currentId(tab);
  if (!tab->newsModel_->duplicates_.count(id)) return;
  const QPoint position = QCursor::pos();
  menu.addAction(QCoreApplication::translate("DuplicateNews", "Show Duplicate Articles"), tab,
                 [tab, id, position] { showMenu(tab, id, position); }, Qt::QueuedConnection);
  menu.addSeparator();
}

void DuplicateList::markRead(NewsTabWidget *tab, const QVector<int> &representatives)
{
  if (!DuplicateOption::marksRead()) return;
  QStringList ids;
  QSet<int> feedIds;
  for (const int representative : representatives) {
    const auto unread = tab->newsModel_->duplicates_.takeUnread(representative);
    for (const auto &article : unread) {
      ids.append(QString::number(article.id));
      feedIds.insert(article.feedId);
    }
  }
  if (ids.isEmpty()) return;
  mainApp->sqlQueryExec(QStringLiteral("UPDATE news SET new=0, read=1 WHERE read=0 AND id IN (%1)")
                            .arg(ids.join(QLatin1Char(','))));
  for (const int feedId : std::as_const(feedIds)) mainApp->mainWindow()->slotUpdateStatus(feedId);
  mainApp->mainWindow()->recountCategoryCounts();
}

void DuplicateList::addToDelete(NewsTabWidget *tab, QVector<int> &ids, QSet<int> &feedIds)
{
  const MainWindow *window = mainApp->mainWindow();
  const QVector<int> representatives = ids;
  for (const int representative : representatives) {
    const auto hidden = tab->newsModel_->duplicates_.hidden(representative);
    for (const auto &article : hidden) {
      if (NewsRetention::isDeleteProtected(window->notDeleteStarred_, window->notDeleteLabeled_,
                                           article.starred, article.label)) continue;
      ids.append(article.id);
      feedIds.insert(article.feedId);
    }
  }
}
