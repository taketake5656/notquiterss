// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef JPDEFAULTS_H
#define JPDEFAULTS_H

#include <QFont>

// 日本語版フォークの初期設定
namespace JpDefaults {
// QuiteRSS（Qt 5）と同じGDIで文字を描く。QApplicationの作成中だけ有効にする
class GdiFontScope {
public:
  GdiFontScope();
  ~GdiFontScope();
private:
  bool active_ = false;
};

// 設定画面のフォント一覧での位置。本家の5項目の後ろに置く
inline constexpr int uiFontRow = 5;

// メニューやダイアログを含む、画面全体の既定フォント
QFont defaultUiFont();
// 保存済みのフォントをアプリケーション全体に適用する
void applyUiFont();
// 一覧と記事の既定フォント
QString defaultListFontFamily();
// 画面全体のフォントを保存し、すぐに適用する
void setUiFont(const QFont &font);
}

#endif // JPDEFAULTS_H
