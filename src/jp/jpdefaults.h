// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef JPDEFAULTS_H
#define JPDEFAULTS_H

#include <QString>

// 日本語版フォークの初期設定
namespace JpDefaults {
// 以前の版が保存した画面全体のフォントを、本家の設定（InterfaceFont）に一度だけ移す
void migrateUiFont();
// 一覧と記事の既定フォント
QString defaultListFontFamily();
}

#endif // JPDEFAULTS_H
