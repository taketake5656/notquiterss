// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MIGRATIONDIALOG_H
#define MIGRATIONDIALOG_H

#include "quiterssmigration.h"

#include <QDialog>
#include <QTemporaryDir>

#include <functional>
#include <memory>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QThread;

class MigrationDialog : public QDialog
{
  Q_OBJECT
public:
  explicit MigrationDialog(QWidget *parent);
  ~MigrationDialog() override;

  // 起動時、設定とDBを読む前に呼ぶ
  static void applyScheduled();
  // applyScheduled() の結果を、画面ができてから知らせる
  static void showResult(QWidget *parent);

  // 予約済みの移行があれば、取り消すか尋ねる。続けてよければtrue
  static bool confirmReplacingScheduled(QWidget *parent);

  // 閉じた後に、アプリを終了するか
  bool exitRequested() const { return exitRequested_; }

  void reject() override;

private:
  void browse();
  void check();
  void migrate();
  void showInspection();
  void setBusy(bool busy, const QString &message = {});
  void run(std::function<void()> work, std::function<void()> done);

  QLineEdit *folder_;
  QPushButton *browse_;
  QPushButton *check_;
  QLabel *details_;
  QCheckBox *settings_;
  QPushButton *migrate_;
  QThread *thread_ = nullptr;
  std::unique_ptr<QTemporaryDir> work_;
  QuiteRssMigration::Inspection inspection_;
  QString error_;
  bool ok_ = false;
  bool exitRequested_ = false;
};

#endif // MIGRATIONDIALOG_H
