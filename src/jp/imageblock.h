// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef JP_IMAGEBLOCK_H
#define JP_IMAGEBLOCK_H

class OptionsPageBuilder;
class QUrl;
class QWidget;

// 指定したドメインの画像を記事に表示せず、通信もしない。GUIスレッドで使う
namespace ImageBlock {
bool isBlocked(const QUrl &url);
// 設定画面の入力欄。saveOptionには、入力欄を置いたページを渡す
void addOption(OptionsPageBuilder &builder);
void saveOption(QWidget *page);
}

#endif // JP_IMAGEBLOCK_H
