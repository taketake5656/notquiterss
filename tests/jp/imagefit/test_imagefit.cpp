// SPDX-License-Identifier: GPL-3.0-or-later
#include "jp/imagefit.h"

#include <QtTest>

class ImageFitTest : public QObject
{
  Q_OBJECT
private slots:
  void keepAspect_data()
  {
    QTest::addColumn<QSizeF>("declared");
    QTest::addColumn<QSize>("actual");
    QTest::addColumn<QSizeF>("expected");
    QTest::newRow("same ratio") << QSizeF(600, 400) << QSize(1200, 800) << QSizeF(600, 400);
    QTest::newRow("landscape in a portrait box") << QSizeF(1300, 1500) << QSize(2600, 1500) << QSizeF(1300, 750);
    QTest::newRow("portrait in a wider box") << QSizeF(1300, 1500) << QSize(1000, 2000) << QSizeF(750, 1500);
    QTest::newRow("small image keeps the declared width") << QSizeF(1300, 1500) << QSize(130, 100) << QSizeF(1300, 1000);
    QTest::newRow("spacer") << QSizeF(600, 20) << QSize(1, 1) << QSizeF(600, 20);
    QTest::newRow("rule") << QSizeF(600, 2) << QSize(100, 10) << QSizeF(600, 2);
  }

  void keepAspect()
  {
    QFETCH(QSizeF, declared);
    QFETCH(QSize, actual);
    QFETCH(QSizeF, expected);
    QCOMPARE(ImageFit::keepAspect(declared, actual), expected);
  }
};

QTEST_APPLESS_MAIN(ImageFitTest)
#include "test_imagefit.moc"
