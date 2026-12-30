// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef VERIFICATIONDIALOG_H
#define VERIFICATIONDIALOG_H

#include <QByteArray>
#include <QDialog>
#include <QUrl>

class QLabel;
class WebViewSession;
struct WebViewResponse;

// 利用者が確認画面を操作する窓。アプリは待つだけで、画面を操作しない。
// フィードを受け取ると自動で閉じる
class VerificationDialog : public QDialog
{
  Q_OBJECT
public:
  VerificationDialog(const QUrl &feed, QWidget *parent);
  ~VerificationDialog() override;

  QByteArray data() const { return data_; }
  QString codecName() const { return codecName_; }

private:
  void received(const WebViewResponse &response);

  QUrl feed_;
  QByteArray data_;
  QString codecName_;
  QLabel *status_;
  WebViewSession *session_;
};

#endif // VERIFICATIONDIALOG_H
