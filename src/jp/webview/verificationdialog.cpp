// SPDX-License-Identifier: GPL-3.0-or-later
#include "verificationdialog.h"

#include "feedbody.h"
#include "webviewsession.h"
#include "jp/directsites/directsites.h"

#include <QDialogButtonBox>
#include <QLabel>
#include <QVBoxLayout>

VerificationDialog::VerificationDialog(const QUrl &feed, QWidget *parent)
  : QDialog(parent)
  , feed_(feed)
{
  setWindowTitle(tr("Verify in Browser"));
  setWindowFlag(Qt::WindowMaximizeButtonHint);
  resize(900, 700);

  auto *layout = new QVBoxLayout(this);
  auto *description = new QLabel(tr("If %1 asks you to confirm that you are human, please do so below. "
                                    "This window closes when the feed has been received.").arg(feed.host()));
  description->setTextFormat(Qt::PlainText);
  description->setWordWrap(true);
  layout->addWidget(description);

  auto *host = new QWidget();
  host->setAttribute(Qt::WA_NativeWindow);
  layout->addWidget(host, 1);

  status_ = new QLabel(tr("Loading…"));
  status_->setTextFormat(Qt::PlainText);
  status_->setWordWrap(true);
  layout->addWidget(status_);

  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  layout->addWidget(buttons);

  session_ = new WebViewSession(host, WebViewSession::Mode::Interactive,
                                DirectSites::contains(feed), this);
  connect(session_, &WebViewSession::responseReceived, this, &VerificationDialog::received);
  connect(session_, &WebViewSession::loadFailed, status_, &QLabel::setText);
  connect(session_, &WebViewSession::sessionFailed, status_, &QLabel::setText);
  session_->navigate(feed);
}

VerificationDialog::~VerificationDialog()
{
  // 表示先の窓より先にブラウザを閉じる
  delete session_;
}

void VerificationDialog::received(const WebViewResponse &response)
{
  if (response.challenge) {
    status_->setText(tr("Waiting for the verification to finish…"));
  } else if (response.tooLarge) {
    status_->setText(tr("Feed exceeds the %1 MiB size limit.").arg(WebViewSession::BodyLimit / (1024 * 1024)));
  } else if (response.status == 200 && FeedBody::isFeed(response.body) &&
             FeedBody::sameSite(feed_, response.url)) {
    data_ = response.body;
    codecName_ = FeedBody::charset(response.contentType);
    accept();
  } else if (response.status != 200) {
    status_->setText(tr("HTTP error %1").arg(response.status));
  } else {
    status_->setText(tr("This page is not an RSS or Atom feed."));
  }
}
