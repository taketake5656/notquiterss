#ifndef JP_PINNEDHEADER_H
#define JP_PINNEDHEADER_H

#include <QWidget>

class QTextBrowser;
class QTextCursor;
class QUrl;

// スクロールしても、記事のヘッダ（題名、日時、著者、ラベル）を記事欄の上端に表示し続ける。
// 文書は変えずに、同じ文書の先頭部分を重ねて描く。コピー、検索、印刷には影響しない。
class PinnedHeader : public QWidget
{
  Q_OBJECT
public:
  explicit PinnedHeader(QTextBrowser *view);

  // 1件表示のときだけ有効にする（新聞形式では固定しない）
  void setActive(bool active);
  // 固定する高さ。固定しないときは0
  int pinnedHeight() const;
  // 見出しへ移動し、ヘッダの裏に隠れない位置に合わせる
  void scrollToAnchor(const QString &name);
  // 選択した文字がヘッダの裏にあれば、見える位置までずらす
  void revealCursor();
  // 右クリックメニューを出す画面上の位置
  QPoint menuPosition(const QPoint &viewportPos) const;

public slots:
  void sync();

signals:
  void linkClicked(const QUrl &url);
  void linkHovered(const QString &url);
  void contextMenuRequested(const QPoint &viewportPos);

protected:
  bool eventFilter(QObject *object, QEvent *event) override;
  void paintEvent(QPaintEvent *event) override;
  void mousePressEvent(QMouseEvent *event) override;
  void mouseMoveEvent(QMouseEvent *event) override;
  void mouseReleaseEvent(QMouseEvent *event) override;
  void mouseDoubleClickEvent(QMouseEvent *event) override;
  void leaveEvent(QEvent *event) override;
  void wheelEvent(QWheelEvent *event) override;
  void contextMenuEvent(QContextMenuEvent *event) override;

private:
  QPointF toDocument(const QPoint &pos) const;
  QString anchorAt(const QPoint &pos) const;
  void select(const QTextCursor &cursor);
  void adjustPageStep(int action);

  QTextBrowser *view_;
  bool active_ = false;
  QString pressed_, hovered_;
  QPoint pressPos_;
  int selectFrom_ = -1;
  bool selecting_ = false;
  QPoint menuPos_;
  bool menuOpen_ = false;
};

#endif
