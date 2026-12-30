// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef DUPLICATEOPTION_H
#define DUPLICATEOPTION_H

class OptionsPageBuilder;
class QWidget;

// 重複記事のまとめの設定。取得用のスレッドからも読む
namespace DuplicateOption {
bool isEnabled();
bool byTitle();
bool marksRead();
void setEnabled(bool enabled);

void addOption(OptionsPageBuilder &builder);
// 変更があればtrueを返す
bool saveOption(QWidget *page);
}

#endif // DUPLICATEOPTION_H
