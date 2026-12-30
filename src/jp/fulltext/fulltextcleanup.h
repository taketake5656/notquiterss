// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef FULLTEXTCLEANUP_H
#define FULLTEXTCLEANUP_H

#include <QStringList>

class OptionsPageBuilder;
class QSqlQuery;
class QWidget;
class Settings;

// クリーンアップで、記事を残したまま古い全文だけを消す
namespace FullTextCleanup {
void addOption(OptionsPageBuilder &builder, QWidget *page);
void saveOption(const QWidget *page, Settings &settings);
// クリーンアップのトランザクションの中で、記事の削除のあとに呼ぶ。settingsはその画面の設定。
// 終了時の自動のクリーンアップでは、削除された記事の全文だけを消す
bool run(QSqlQuery &query, Settings &settings, const QStringList &feedIds, bool isShutdown);
// 結果の画面に足す文。古い全文を消していなければ空
QString takeResult();
}

#endif // FULLTEXTCLEANUP_H
