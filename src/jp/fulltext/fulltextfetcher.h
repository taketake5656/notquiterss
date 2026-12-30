// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef FULLTEXTFETCHER_H
#define FULLTEXTFETCHER_H

#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QString>
#include <QUrl>
#include <QVector>

// 記事ページを取得し、本文を取り出す。GUIスレッドで使う。
// フィードのCookieと認証情報は送らない。確認画面が出たら、操作せずに失敗とする
class FullTextFetcher : public QObject
{
  Q_OBJECT
public:
  struct Request {
    int newsId = 0;
    QUrl url;
    QString title;
    QString xpath;
  };

  explicit FullTextFetcher(QObject *parent);

  // urgentなら、待っている要求より先に取得する
  void fetch(const Request &request, bool urgent);
  bool isPending(int newsId) const { return pending_.contains(newsId); }

signals:
  // htmlが空なら失敗で、errorに理由が入る
  void finished(int newsId, const QString &html, const QString &error);

private:
  void startNext();
  void get(const Request &request, const QString &host, const QUrl &url, int redirects);
  void receive(QNetworkReply *reply, const Request &request, const QString &host, int redirects);
  void complete(const Request &request, const QString &host, const QString &html, const QString &error);

  QNetworkAccessManager network_;
  QVector<Request> queue_;
  QSet<int> pending_;
  QSet<QString> activeHosts_; // 同じサイトへの同時接続は1件にする
};

#endif // FULLTEXTFETCHER_H
