#include "pinnedheader.h"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextFrame>
#include <QUrl>
#include <QWheelEvent>
#include <QtMath>

// viewportの子にすると一緒にスクロールされるので、並べて重ねる
PinnedHeader::PinnedHeader(QTextBrowser *view)
  : QWidget(view)
  , view_(view)
{
  setObjectName("pinnedHeader");
  setAttribute(Qt::WA_OpaquePaintEvent);
  setMouseTracking(true);
  hide();
  QScrollBar *bar = view->verticalScrollBar();
  connect(bar, &QScrollBar::valueChanged, this, &PinnedHeader::sync);
  connect(bar, &QScrollBar::rangeChanged, this, &PinnedHeader::sync);
  connect(bar, &QScrollBar::actionTriggered, this, &PinnedHeader::adjustPageStep);
  connect(view->horizontalScrollBar(), &QScrollBar::valueChanged, this, &PinnedHeader::sync);
  connect(view, &QTextEdit::textChanged, this, &PinnedHeader::sync);
  connect(view, &QTextEdit::selectionChanged, this, &PinnedHeader::sync);
  view->viewport()->installEventFilter(this);
}

void PinnedHeader::setActive(bool active)
{
  active_ = active;
  sync();
}

int PinnedHeader::pinnedHeight() const
{
  if (!active_) return 0;
  // ひな形の先頭の表がヘッダで、本文の表の直前の段落が区切り線
  const QTextDocument *doc = view_->document();
  const auto frames = doc->rootFrame()->childFrames();
  if (frames.size() < 2) return 0;
  const QTextBlock separator = doc->findBlock(frames.at(1)->firstPosition() - 1);
  if (!separator.isValid() || separator.position() <= frames.first()->lastPosition()) return 0;
  const int height = qCeil(doc->documentLayout()->blockBoundingRect(separator).bottom());
  // 本文が読めなくなるほど高いヘッダは固定しない
  return height > 0 && height * 3 <= view_->viewport()->height() ? height : 0;
}

void PinnedHeader::sync()
{
  const int height = active_ && view_->verticalScrollBar()->value() > 0 ? pinnedHeight() : 0;
  if (height == 0) {
    hide();
    return;
  }
  const QRect area = view_->viewport()->geometry();
  setGeometry(area.x(), area.y(), area.width(), height);
  if (isHidden()) {
    raise();
    show();
  }
  update();
}

void PinnedHeader::scrollToAnchor(const QString &name)
{
  QScrollBar *bar = view_->verticalScrollBar();
  const int before = bar->value();
  view_->scrollToAnchor(name);
  if (bar->value() != before) bar->setValue(bar->value() - pinnedHeight());
}

void PinnedHeader::revealCursor()
{
  QScrollBar *bar = view_->verticalScrollBar();
  const int height = pinnedHeight();
  const int top = view_->cursorRect().top();
  if (top < height && top + bar->value() >= height) bar->setValue(bar->value() + top - height);
}

QPoint PinnedHeader::menuPosition(const QPoint &viewportPos) const
{
  return menuOpen_ ? menuPos_ : view_->viewport()->mapToGlobal(viewportPos);
}

// 1ページ分の移動で、ヘッダの裏に隠れる行を読み飛ばさないようにする
void PinnedHeader::adjustPageStep(int action)
{
  QScrollBar *bar = view_->verticalScrollBar();
  const int step = bar->pageStep() - pinnedHeight();
  if (action == QAbstractSlider::SliderPageStepAdd) bar->setSliderPosition(bar->value() + step);
  else if (action == QAbstractSlider::SliderPageStepSub) bar->setSliderPosition(bar->value() - step);
}

bool PinnedHeader::eventFilter(QObject *object, QEvent *event)
{
  // 文書の幅が変わった後で合わせる
  if (object == view_->viewport() && event->type() == QEvent::Resize)
    QMetaObject::invokeMethod(this, &PinnedHeader::sync, Qt::QueuedConnection);
  return QWidget::eventFilter(object, event);
}

void PinnedHeader::paintEvent(QPaintEvent *event)
{
  QPainter painter(this);
  painter.fillRect(event->rect(), view_->palette().color(QPalette::Base));
  const int x = view_->horizontalScrollBar()->value();
  painter.translate(-x, 0);

  QAbstractTextDocumentLayout::PaintContext context;
  context.palette = view_->palette();
  context.clip = QRectF(event->rect().translated(x, 0));
  const auto marks = view_->extraSelections();
  for (const QTextEdit::ExtraSelection &mark : marks) {
    QAbstractTextDocumentLayout::Selection selection;
    selection.cursor = mark.cursor;
    selection.format = mark.format;
    context.selections.append(selection);
  }
  if (view_->textCursor().hasSelection()) {
    const auto group = view_->hasFocus() ? QPalette::Active : QPalette::Inactive;
    QAbstractTextDocumentLayout::Selection selection;
    selection.cursor = view_->textCursor();
    selection.format.setBackground(context.palette.brush(group, QPalette::Highlight));
    selection.format.setForeground(context.palette.brush(group, QPalette::HighlightedText));
    context.selections.append(selection);
  }
  painter.setClipRect(context.clip);
  view_->document()->documentLayout()->draw(&painter, context);
}

QPointF PinnedHeader::toDocument(const QPoint &pos) const
{
  // ヘッダから本文へ出たら、その位置に見えている本文を指す
  return QPointF(pos.x() + view_->horizontalScrollBar()->value(),
                 pos.y() < height() ? pos.y() : pos.y() + view_->verticalScrollBar()->value());
}

QString PinnedHeader::anchorAt(const QPoint &pos) const
{
  return rect().contains(pos) ? view_->document()->documentLayout()->anchorAt(toDocument(pos)) : QString();
}

void PinnedHeader::select(const QTextCursor &cursor)
{
  const int value = view_->verticalScrollBar()->value();
  view_->setTextCursor(cursor);
  view_->verticalScrollBar()->setValue(value);
}

void PinnedHeader::mousePressEvent(QMouseEvent *event)
{
  view_->setFocus(Qt::MouseFocusReason);
  pressed_ = anchorAt(event->pos());
  pressPos_ = event->pos();
  selecting_ = false;
  selectFrom_ = event->button() == Qt::LeftButton
      ? view_->document()->documentLayout()->hitTest(toDocument(pressPos_), Qt::FuzzyHit) : -1;
  if (selectFrom_ >= 0 && view_->textCursor().hasSelection()) {
    QTextCursor cursor(view_->document());
    cursor.setPosition(selectFrom_);
    select(cursor);
  }
}

void PinnedHeader::mouseMoveEvent(QMouseEvent *event)
{
  if (event->buttons() & Qt::LeftButton) {
    if (selectFrom_ < 0) return;
    if (!selecting_ && (event->pos() - pressPos_).manhattanLength() < QApplication::startDragDistance()) return;
    selecting_ = true;
    const int to = view_->document()->documentLayout()->hitTest(toDocument(event->pos()), Qt::FuzzyHit);
    if (to < 0) return;
    QTextCursor cursor(view_->document());
    cursor.setPosition(qMin(selectFrom_, view_->document()->characterCount() - 1));
    cursor.setPosition(to, QTextCursor::KeepAnchor);
    select(cursor);
    return;
  }
  const QString anchor = anchorAt(event->pos());
  const bool text = view_->document()->documentLayout()->hitTest(toDocument(event->pos()), Qt::ExactHit) >= 0;
  setCursor(!anchor.isEmpty() ? Qt::PointingHandCursor : text ? Qt::IBeamCursor : Qt::ArrowCursor);
  if (anchor == hovered_) return;
  hovered_ = anchor;
  emit linkHovered(anchor);
}

void PinnedHeader::mouseReleaseEvent(QMouseEvent *event)
{
  const QString anchor = pressed_;
  pressed_.clear();
  selectFrom_ = -1;
  if (selecting_ || anchor.isEmpty() || anchor != anchorAt(event->pos())) return;
  if (event->button() == Qt::LeftButton || event->button() == Qt::MiddleButton)
    emit linkClicked(QUrl(anchor));
}

void PinnedHeader::mouseDoubleClickEvent(QMouseEvent *event)
{
  if (event->button() != Qt::LeftButton) return;
  const int position = view_->document()->documentLayout()->hitTest(toDocument(event->pos()), Qt::FuzzyHit);
  if (position < 0) return;
  QTextCursor cursor(view_->document());
  cursor.setPosition(position);
  cursor.select(QTextCursor::WordUnderCursor);
  select(cursor);
}

void PinnedHeader::leaveEvent(QEvent *event)
{
  if (!hovered_.isEmpty()) {
    hovered_.clear();
    emit linkHovered(QString());
  }
  QWidget::leaveEvent(event);
}

void PinnedHeader::wheelEvent(QWheelEvent *event)
{
  // 親に渡しても無視されるので、本文の上で回したのと同じに扱う
  QApplication::sendEvent(view_->viewport(), event);
}

void PinnedHeader::contextMenuEvent(QContextMenuEvent *event)
{
  event->accept();
  menuPos_ = event->globalPos();
  menuOpen_ = true;
  emit contextMenuRequested(QPoint(event->pos().x(), event->pos().y() - view_->verticalScrollBar()->value()));
  menuOpen_ = false;
}
