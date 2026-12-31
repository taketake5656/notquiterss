// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/wizardbackbutton.h"

#include <QWizardPage>
#include <QtTest>

class WizardBackButtonTest : public QObject
{
  Q_OBJECT

  static int visibleArrows(const QWizard &wizard)
  {
    int count = 0;
    for (const QAbstractButton *button : wizard.findChildren<QAbstractButton *>())
      count += button->metaObject() == &QAbstractButton::staticMetaObject && button->isVisible();
    return count;
  }

private slots:
  void hidden()
  {
    QWizard wizard;
    wizard.setWizardStyle(QWizard::ModernStyle);
    wizard.setOptions(QWizard::NoBackButtonOnStartPage);
    WizardBackButton::hide(&wizard);
    for (int i = 0; i < 2; ++i) wizard.addPage(new QWizardPage);
    wizard.show();
    QVERIFY(QTest::qWaitForWindowExposed(&wizard));
    QCOMPARE(visibleArrows(wizard), 0);
    // ページを切り替えても「←」は戻らず、下の「戻る」は使える
    wizard.next();
    QCOMPARE(visibleArrows(wizard), 0);
    QVERIFY(wizard.button(QWizard::BackButton)->isVisible());
    wizard.back();
    QCOMPARE(wizard.currentId(), 0);
    QCOMPARE(visibleArrows(wizard), 0);
  }
};
QTEST_MAIN(WizardBackButtonTest)
#include "test_wizardbackbutton.moc"
