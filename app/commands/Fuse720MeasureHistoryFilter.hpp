// SPDX-License-Identifier: MIT
#pragma once

#include "../framework/Fuse720WorkspaceProfile.hpp"

#include <QCoreApplication>
#include <QLineEdit>
#include <QRegularExpression>

namespace mitcad::fuse720 {

// Filter only the presentation, never the underlying measurement history.
// Search terms must all occur, but may span summary and detailed values.
inline bool measureHistoryMatches(const QString& query, const QString& summary, const QString& details) {
  const auto terms = query.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
  for (const auto& term : terms) {
    if (!summary.contains(term, Qt::CaseInsensitive) && !details.contains(term, Qt::CaseInsensitive)) {
      return false;
    }
  }
  return true;
}

inline QLineEdit* makeMeasureHistoryFilter(WorkspaceProfile profile, QWidget* parent) {
  if (profile != WorkspaceProfile::B) {
    return nullptr;
  }
  auto* filter = new QLineEdit(parent);
  filter->setObjectName(QStringLiteral("fuse720MeasureHistoryFilter"));
  filter->setAccessibleName(QCoreApplication::translate("MeasureHistoryView", "Filter measurement history"));
  filter->setPlaceholderText(QCoreApplication::translate("MeasureHistoryView", "Filter measurements"));
  filter->setToolTip(QCoreApplication::translate(
      "MeasureHistoryView", "Find picks, values, units or row numbers. Copy All and Clear still affect the full history."));
  filter->setClearButtonEnabled(true);
  return filter;
}

} // namespace mitcad::fuse720