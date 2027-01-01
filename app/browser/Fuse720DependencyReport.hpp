// SPDX-License-Identifier: MIT
#pragma once
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QStringList>
#include <QVBoxLayout>

namespace mitcad::fuse720 {
// Receives a validated, immutable model-reported snapshot. Searching this
// report never changes the timeline's filter, selection, marker or document.
inline QDialog* dependencyReport(QWidget* parent, const QString& title,
                                 const QString& summary, const QStringList& rows) {
  const auto tr = [](const char* text) { return QCoreApplication::translate("Fuse720DependencyReport", text); };
  auto* dialog = new QDialog(parent);
  dialog->setObjectName(QStringLiteral("fuse720DependencyReadout"));
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(title);
  auto* layout = new QVBoxLayout(dialog);
  auto* headline = new QLabel(summary, dialog);
  headline->setObjectName(QStringLiteral("fuse720DependencySummary"));
  headline->setTextFormat(Qt::PlainText);
  headline->setWordWrap(true);
  headline->setTextInteractionFlags(Qt::TextSelectableByMouse);
  layout->addWidget(headline);
  if (!rows.isEmpty()) {
    auto* search = new QLineEdit(dialog);
    search->setObjectName(QStringLiteral("fuse720DependencySearch"));
    search->setPlaceholderText(tr("Find IDs, names or last shown statuses"));
    search->setAccessibleName(tr("Filter dependency report"));
    search->setClearButtonEnabled(true);
    layout->addWidget(search);
    auto* count = new QLabel(dialog);
    count->setObjectName(QStringLiteral("fuse720DependencyCount"));
    layout->addWidget(count);
    auto* detail = new QPlainTextEdit(dialog);
    detail->setObjectName(QStringLiteral("fuse720DependencyRows"));
    detail->setReadOnly(true);
    detail->setAccessibleName(tr("Model-reported dependent feature rows"));
    detail->setPlaceholderText(tr("No matching dependent features. Clear the report filter to see all."));
    detail->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    layout->addWidget(detail, 1);
    const auto update = [rows, detail, count, tr](const QString& query) {
      QStringList matches;
      for (const QString& row : rows) {
        if (row.contains(query.trimmed(), Qt::CaseInsensitive)) {
          matches.append(row);
        }
      }
      count->setText(tr("%1 of %2 reported dependent features").arg(matches.size()).arg(rows.size()));
      detail->setPlainText(matches.join(QLatin1Char('\n')));
    };
    QObject::connect(search, &QLineEdit::textChanged, dialog, update);
    update(QString());
    dialog->resize(620, 420);
    search->setFocus();
  }
  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
  QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
  layout->addWidget(buttons);
  return dialog;
}
} // namespace mitcad::fuse720
