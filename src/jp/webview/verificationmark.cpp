// SPDX-License-Identifier: GPL-3.0-or-later
#include "verificationmark.h"

#include <QMouseEvent>
#include <QTreeView>

#include <utility>

VerificationMark::VerificationMark(QTreeView *view, Check waiting, Index clicked)
  : QObject(view), view_(view), waiting_(std::move(waiting)), clicked_(std::move(clicked))
{
  view->viewport()->setMouseTracking(true); // ボタンを押していなくても、カーソルの形を変える
  view->viewport()->installEventFilter(this);
}

QRect VerificationMark::markRect(const QRect &row, int fontHeight, bool rtl)
{
  const int width = qMin(row.height() - 2, qMax(16, fontHeight)) + 4;
  return QRect(rtl ? row.left() : row.right() - width + 1, row.top(), width, row.height());
}

QModelIndex VerificationMark::markAt(const QPoint &pos) const
{
  const QModelIndex index = view_->indexAt(pos);
  if (!index.isValid() ||
      !markRect(view_->visualRect(index), view_->fontMetrics().height(), view_->isRightToLeft()).contains(pos) ||
      !waiting_(index))
    return {};
  return index;
}

bool VerificationMark::eventFilter(QObject *watched, QEvent *event)
{
  switch (event->type()) {
  case QEvent::MouseButtonPress:
  case QEvent::MouseButtonDblClick: {
    auto *mouse = static_cast<QMouseEvent *>(event);
    if (mouse->button() != Qt::LeftButton) break;
    const QModelIndex index = markAt(mouse->position().toPoint());
    if (!index.isValid()) break;
    // 行の選択、ドラッグ、ダブルクリックでの更新は始めない
    pressed_ = index;
    active_ = true;
    return true;
  }
  case QEvent::MouseMove: {
    if (active_) return true;
    const bool hover = markAt(static_cast<QMouseEvent *>(event)->position().toPoint()).isValid();
    if (hover != hover_) {
      hover_ = hover;
      if (hover) view_->viewport()->setCursor(Qt::PointingHandCursor);
      else view_->viewport()->unsetCursor();
    }
    break;
  }
  case QEvent::MouseButtonRelease: {
    auto *mouse = static_cast<QMouseEvent *>(event);
    if (!active_ || mouse->button() != Qt::LeftButton) break;
    active_ = false;
    const QModelIndex index = markAt(mouse->position().toPoint());
    const bool same = index.isValid() && pressed_ == index;
    pressed_ = QPersistentModelIndex();
    if (same) clicked_(index);
    return true;
  }
  case QEvent::Leave:
    if (hover_) view_->viewport()->unsetCursor();
    hover_ = false;
    break;
  default:
    break;
  }
  return QObject::eventFilter(watched, event);
}
