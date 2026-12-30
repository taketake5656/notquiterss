// SPDX-License-Identifier: GPL-3.0-or-later
#include "imagefit.h"

namespace {
const int Thin = 8;
}

QSizeF ImageFit::keepAspect(const QSizeF &declared, const QSize &actual)
{
  if (declared.width() < Thin || declared.height() < Thin ||
      actual.width() < Thin || actual.height() < Thin)
    return declared;
  return QSizeF(actual).scaled(declared, Qt::KeepAspectRatio);
}
