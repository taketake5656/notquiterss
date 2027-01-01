// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef WEBVIEWSESSION_H
#define WEBVIEWSESSION_H

#include <QObject>
#include <QUrl>

#include <memory>

class QWidget;

struct WebViewResponse {
  int status = 0;
  bool challenge = false;    // Cloudflareの確認画面
  bool tooLarge = false;
  QString contentType;
  QByteArray body;           // 状態コードが200のときだけ入る
  QUrl url;
};

// WebView2の画面1つ分。GUIスレッドだけで使う。
// 画面を自動で操作する機能は持たせない。確認画面の操作は利用者が行う
class WebViewSession : public QObject
{
  Q_OBJECT
public:
  enum class Mode {
    Interactive,   // 利用者が操作する窓
    Background     // 裏での取得。別サイトへの移動、入力や許可の要求を拒否する
  };
  static constexpr int BodyLimit = 32 * 1024 * 1024;

  // directなら、アプリのプロキシを使わずにつなぐ
  WebViewSession(QWidget *host, Mode mode, bool direct, QObject *parent = nullptr);
  ~WebViewSession() override;

  // 実行環境があるか。ブラウザは起動しない。どのスレッドからでも呼べる
  static bool available();
  // 専用のプロファイルを置くフォルダ。同じフォルダでは接続の設定を変えられないので、直接つなぐときは分ける
  static QString profileDir(bool direct);

  void navigate(const QUrl &feed);
  void stop();

signals:
  void responseReceived(const WebViewResponse &response);
  // 本文の応答を伴わずに読み込みが終わった
  void loadFailed(const QString &error);
  // 部品自体が使えなくなった
  void sessionFailed(const QString &error);

protected:
  bool eventFilter(QObject *watched, QEvent *event) override;

private:
  struct Private;
  std::unique_ptr<Private> d;
};

#endif // WEBVIEWSESSION_H
