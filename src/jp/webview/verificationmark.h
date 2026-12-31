// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef VERIFICATIONMARK_H
#define VERIFICATIONMARK_H

#include <QObject>
#include <QPersistentModelIndex>
#include <QRect>

#include <functional>

class QTreeView;

// フィードツリーの警告マークを、認証待ちのフィードだけ押せるようにする。
// それ以外の警告マークと行の操作は、元の処理に任せる
class VerificationMark : public QObject
{
public:
  using Index = std::function<void(const QModelIndex &)>;
  using Check = std::function<bool(const QModelIndex &)>;

  // waitingは、その行に警告マークがあり、認証を待っているかを返す
  VerificationMark(QTreeView *view, Check waiting, Index clicked);

  // FeedStatusDelegateがマークを描く範囲。行の高さいっぱいを押せるようにする
  static QRect markRect(const QRect &row, int fontHeight, bool rtl);

protected:
  bool eventFilter(QObject *watched, QEvent *event) override;

private:
  QModelIndex markAt(const QPoint &pos) const;

  QTreeView *view_;
  Check waiting_;
  Index clicked_;
  QPersistentModelIndex pressed_;
  bool active_ = false;   // マークの上で押してから離すまで
  bool hover_ = false;
};

#endif // VERIFICATIONMARK_H
