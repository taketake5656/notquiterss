// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef WIZARDBACKBUTTON_H
#define WIZARDBACKBUTTON_H

#include <QAbstractButton>
#include <QWizard>

namespace WizardBackButton {
// WindowsのQWizardは、使わないスタイルでもタイトルバー用の「←」を表示したままにし、見出しに重ねる。
// 下の「戻る」ボタンはQPushButtonなので対象にならない
inline void hide(QWizard *wizard)
{
  const auto buttons = wizard->findChildren<QAbstractButton *>(Qt::FindDirectChildrenOnly);
  for (QAbstractButton *button : buttons)
    if (button->metaObject() == &QAbstractButton::staticMetaObject) button->hide();
}
}

#endif // WIZARDBACKBUTTON_H
