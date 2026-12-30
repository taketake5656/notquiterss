// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef JP_ARTICLESTYLEOPTION_H
#define JP_ARTICLESTYLEOPTION_H

class OptionsPageBuilder;
class QWidget;

// 記事が指定した色と枠を使うかの設定。GUIスレッドで使う
namespace ArticleStyleOption {
bool isEnabled();
// 設定画面のチェックボックス。saveOptionには、それを置いたページを渡す
void addOption(OptionsPageBuilder &builder);
void saveOption(QWidget *page);
}

#endif // JP_ARTICLESTYLEOPTION_H
