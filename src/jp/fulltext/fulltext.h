// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef FULLTEXT_H
#define FULLTEXT_H

#include <QUrl>

class FeedPropertiesDialog;
class MainWindow;
class NewsTabWidget;
class QComboBox;
class QMenu;
class QSqlDatabase;
class QString;
class QWidget;

// 記事ページから取得した全文の表示。
// 本家のコードからは、ここにある関数と FullTextStore だけを呼ぶ
namespace FullText {
// 抜粋と全文を切り替えるボタン。ニュースのツールバーにも1度だけ加える。ツールバーを作る前に呼ぶ
void createAction(MainWindow *window);
void addMenuAction(MainWindow *window, QMenu *menu);
// 選択中の記事に合わせて、ボタンの状態を変える
void updateAction(NewsTabWidget *tab, bool hasSelection);

// 記事を表示した。全文を表示する記事で、まだ取得していなければ取得する
void articleShown(NewsTabWidget *tab, int newsId, const QUrl &url, const QString &title);
// フィードに新しい記事が届いた
void feedUpdated(int feedId);

void addPropertiesOption(FeedPropertiesDialog *dialog, int feedId);
// 一括設定の画面に置く選択。0が抜粋、1が全文
QComboBox *createBulkEditor();
QString bulkActionName();
// 設定が変わったあとに、表示中の記事を読み込み直す
void refreshAll(MainWindow *window);
// 完全に削除された記事の全文を消す。DBの使用権は呼び出し元が持つ
void removeOrphans(const QSqlDatabase &db);
}

#endif // FULLTEXT_H
