// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef FEEDSORTMENU_H
#define FEEDSORTMENU_H

class MainWindow;
class QMenu;

namespace FeedSortMenu {
// folderId が0なら一番上の階層。並べ替えるものがなければ、押せない状態で加える
void addAction(QMenu *menu, MainWindow *window, int folderId);
}

#endif // FEEDSORTMENU_H
