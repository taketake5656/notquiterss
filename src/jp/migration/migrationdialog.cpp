// SPDX-License-Identifier: GPL-3.0-or-later
#include "migrationdialog.h"

#include "app/mainapplication.h"
#include "backup/databasebackup.h"
#include "preferences/settings.h"

#include <QCheckBox>
#include <QDebug>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSqlDatabase>
#include <QThread>
#include <QVBoxLayout>

namespace {
QuiteRssMigration::Startup startup;

QString countsTable(const QuiteRssMigration::Counts &c)
{
  const struct { QString name; int value; } rows[] = {
    {MigrationDialog::tr("Feeds"), c.feeds},
    {MigrationDialog::tr("Folders"), c.folders},
    {MigrationDialog::tr("Articles"), c.articles},
    {MigrationDialog::tr("Unread"), c.unread},
    {MigrationDialog::tr("Starred"), c.starred},
    {MigrationDialog::tr("Labels"), c.labels},
    {MigrationDialog::tr("Filters"), c.filters},
  };
  QString html = QStringLiteral("<table cellspacing=\"2\">");
  for (const auto &row : rows)
    html += QStringLiteral("<tr><td>%1&nbsp;&nbsp;</td><td align=\"right\">%2</td></tr>")
        .arg(row.name.toHtmlEscaped(), QLocale().toString(row.value));
  return html + QStringLiteral("</table>");
}
}

MigrationDialog::MigrationDialog(QWidget *parent)
  : QDialog(parent)
{
  setWindowTitle(tr("Migrate from QuiteRSS"));
  setMinimumWidth(520);

  auto *intro = new QLabel(tr("Select the folder that contains the QuiteRSS database (feeds.db). "
                              "Close QuiteRSS first. The original files are only read."));
  intro->setWordWrap(true);
  folder_ = new QLineEdit;
  browse_ = new QPushButton(tr("Browse..."));
  check_ = new QPushButton(tr("Check"));
  auto *row = new QHBoxLayout;
  row->addWidget(folder_, 1);
  row->addWidget(browse_);
  row->addWidget(check_);

  details_ = new QLabel;
  details_->setWordWrap(true);
  details_->setMinimumHeight(230);
  details_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
  settings_ = new QCheckBox(tr("Migrate settings too"));
  settings_->setChecked(true);
  settings_->setEnabled(false);

  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
  migrate_ = buttons->addButton(tr("Migrate"), QDialogButtonBox::ActionRole);
  migrate_->setEnabled(false);

  auto *layout = new QVBoxLayout(this);
  layout->addWidget(intro);
  layout->addLayout(row);
  layout->addWidget(details_, 1);
  layout->addWidget(settings_);
  layout->addWidget(buttons);

  connect(buttons, &QDialogButtonBox::rejected, this, &MigrationDialog::reject);
  connect(browse_, &QPushButton::clicked, this, &MigrationDialog::browse);
  connect(check_, &QPushButton::clicked, this, &MigrationDialog::check);
  connect(migrate_, &QPushButton::clicked, this, &MigrationDialog::migrate);
  connect(folder_, &QLineEdit::textChanged, this, [this] {
    // 別のフォルダを調べた結果で移行しない
    migrate_->setEnabled(false);
    settings_->setEnabled(false);
    details_->clear();
    check_->setEnabled(!folder_->text().trimmed().isEmpty());
  });
  check_->setEnabled(false);
  check_->setDefault(true);

  const QString folder = QuiteRssMigration::defaultFolder();
  if (QFileInfo(QDir(folder).filePath(QStringLiteral("feeds.db"))).isFile())
    folder_->setText(QDir::toNativeSeparators(folder));
}

MigrationDialog::~MigrationDialog()
{
  if (thread_) thread_->wait();
}

void MigrationDialog::reject()
{
  // コピーの途中では閉じない。終わってから閉じる
  if (!thread_) QDialog::reject();
}

void MigrationDialog::browse()
{
  const QString folder = QFileDialog::getExistingDirectory(this, tr("Select the QuiteRSS folder"), folder_->text());
  if (folder.isEmpty() || mainApp->isClosing()) return;
  folder_->setText(QDir::toNativeSeparators(folder));
  check();
}

void MigrationDialog::setBusy(bool busy, const QString &message)
{
  for (QWidget *widget : std::initializer_list<QWidget *>{folder_, browse_, check_}) widget->setEnabled(!busy);
  migrate_->setEnabled(false);
  settings_->setEnabled(false);
  if (busy) details_->setText(message);
}

void MigrationDialog::run(std::function<void()> work, std::function<void()> done)
{
  thread_ = QThread::create(std::move(work));
  thread_->setParent(this);
  connect(thread_, &QThread::finished, this, [this, done] {
    thread_->deleteLater();
    thread_ = nullptr;
    done();
  });
  thread_->start();
}

void MigrationDialog::check()
{
  QuiteRssMigration::Source source;
  if (!QuiteRssMigration::locate(folder_->text(), source, error_)) {
    details_->setText(error_.toHtmlEscaped());
    return;
  }
  if (QuiteRssMigration::isRunning(source.folder)) {
    details_->setText(tr("QuiteRSS is running. Close it, then click Check again.").toHtmlEscaped());
    return;
  }
  // 最後に名前の変更だけで置けるよう、DBと同じ場所で作業する
  work_.reset();
  work_.reset(new QTemporaryDir(QDir(mainApp->dataDir()).filePath(QStringLiteral("migration-XXXXXX"))));
  if (!work_->isValid()) {
    details_->setText(work_->errorString().toHtmlEscaped());
    return;
  }
  setBusy(true, tr("Copying and checking the QuiteRSS database..."));
  run([this, source, path = work_->path()] {
    ok_ = QuiteRssMigration::inspect(source, path, inspection_, error_);
  }, [this] {
    setBusy(false);
    if (ok_) {
      showInspection();
    } else {
      qWarning() << "[migration] Check failed:" << error_;
      work_.reset();
      details_->setText(tr("The QuiteRSS database cannot be used.").toHtmlEscaped() + QStringLiteral("<br><br>") +
          error_.toHtmlEscaped() + QStringLiteral("<br><br>") +
          tr("You can still migrate the feeds: export them to an OPML file in QuiteRSS, "
             "then use File - Import Feeds in this application.").toHtmlEscaped());
    }
  });
}

void MigrationDialog::showInspection()
{
  const auto &i = inspection_;
  QStringList notes;
  if (i.source.settings.isEmpty())
    notes << tr("The QuiteRSS settings file was not found. Only the database will be migrated.");
  else
    notes << tr("Settings to migrate: %1 (not migrated: %2)").arg(i.settings.size()).arg(i.skippedSettings);
  if (i.passwords > 0)
    notes << tr("Saved passwords (%1) are not migrated.").arg(i.passwords);
  notes << tr("All feeds and articles in this application will be replaced. A backup is created first.");
  QString html = countsTable(i.counts);
  for (const QString &note : std::as_const(notes))
    html += QStringLiteral("<p>%1</p>").arg(note.toHtmlEscaped());
  details_->setText(html);
  settings_->setEnabled(!i.settings.isEmpty());
  migrate_->setEnabled(true);
}

void MigrationDialog::migrate()
{
  if (QMessageBox::warning(this, windowTitle(),
          tr("All feeds and articles in this application will be replaced with the QuiteRSS data. Continue?"),
          QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes ||
      mainApp->isClosing()) return;

  const bool withSettings = settings_->isEnabled() && settings_->isChecked();
  setBusy(true, tr("Creating a backup..."));
  details_->repaint();
  const auto backup = DatabaseBackup::create(QSqlDatabase::database(), DatabaseBackup::Trigger::Manual, 0);
  if (backup.directory.isEmpty()) {
    setBusy(false);
    showInspection();
    QMessageBox::critical(this, windowTitle(), backup.error);
    return;
  }
  setBusy(true, tr("Preparing the database..."));
  run([this, withSettings, live = mainApp->dbFileName()] {
    ok_ = QuiteRssMigration::schedule(inspection_, withSettings, live, error_);
  }, [this, directory = backup.directory] {
    work_.reset();
    setBusy(false);
    details_->clear();
    if (!ok_) {
      qWarning() << "[migration] Preparation failed:" << error_;
      QMessageBox::critical(this, windowTitle(),
          tr("The migration was not performed. Your current data is unchanged.\n\n%1").arg(error_));
      return;
    }
    qInfo() << "[migration] Scheduled for the next start";
    QMessageBox box(QMessageBox::Information, windowTitle(),
        tr("The data is ready. Exit the application and start it again to complete the migration.\n\n"
           "Backup of the current data:\n%1").arg(QDir::toNativeSeparators(directory)),
        QMessageBox::NoButton, this);
    QPushButton *exit = box.addButton(tr("Exit Now"), QMessageBox::AcceptRole);
    box.addButton(tr("Later"), QMessageBox::RejectRole);
    box.exec();
    exitRequested_ = box.clickedButton() == exit;
    accept();
  });
}

void MigrationDialog::applyScheduled()
{
  const QString database = mainApp->dbFileName();
  startup = QuiteRssMigration::installScheduled(database);
  if (startup.outcome == QuiteRssMigration::Outcome::Failed)
    qWarning() << "[migration] Failed, continuing with the previous data:" << startup.error;
  if (startup.outcome != QuiteRssMigration::Outcome::Installed) return;

  Settings settings;
  for (auto it = startup.settings.cbegin(); it != startup.settings.cend(); ++it)
    settings.setValue(it.key(), it.value());
  // 保存できなければ情報を残し、次の起動でもう一度保存する
  if (Settings::syncSettings())
    QuiteRssMigration::finishStartup(database);
  else
    qWarning() << "[migration] Cannot save the migrated settings";
  qInfo() << "[migration] Installed: feeds" << startup.installed.feeds << "folders" << startup.installed.folders
          << "articles" << startup.installed.articles << "unread" << startup.installed.unread
          << "settings" << startup.settings.size();
}

bool MigrationDialog::confirmReplacingScheduled(QWidget *parent)
{
  const QString database = mainApp->dbFileName();
  if (!QuiteRssMigration::isScheduled(database)) return true;
  if (QMessageBox::question(parent, tr("Migrate from QuiteRSS"),
          tr("A migration is already waiting for the next start. Cancel it?")) != QMessageBox::Yes)
    return false;
  if (QuiteRssMigration::cancelScheduled(database)) return true;
  QMessageBox::warning(parent, tr("Migrate from QuiteRSS"), tr("Could not cancel the migration."));
  return false;
}

void MigrationDialog::showResult(QWidget *parent)
{
  const auto result = std::exchange(startup, {});
  if (result.outcome == QuiteRssMigration::Outcome::Failed) {
    QMessageBox::warning(parent, tr("Migrate from QuiteRSS"),
        tr("The migration was not performed. Your current data is unchanged.\n\n%1").arg(result.error));
  } else if (result.outcome == QuiteRssMigration::Outcome::Installed) {
    const bool same = result.error.isEmpty() && result.installed == result.expected;
    QMessageBox box(same ? QMessageBox::Information : QMessageBox::Warning, tr("Migrate from QuiteRSS"),
        QStringLiteral("<p>%1</p>").arg((same
            ? tr("The migration is complete. The counts match the QuiteRSS data.")
            : tr("The database was replaced, but the counts do not match the QuiteRSS data.")).toHtmlEscaped()) +
        countsTable(result.installed) +
        QStringLiteral("<p>%1</p>").arg(tr("Migrated settings: %1").arg(result.settings.size()).toHtmlEscaped()),
        QMessageBox::Ok, parent);
    box.setTextFormat(Qt::RichText);
    box.exec();
  }
}
