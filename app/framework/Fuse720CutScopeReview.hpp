// SPDX-License-Identifier: MIT
#pragma once
#include <QCoreApplication>
#include <QJsonObject>
#include <QJsonArray>
#include <QString>
#include "Fuse720WorkspaceProfile.hpp"

namespace mitcad::fuse720 {
// Report facts only, never an inferred participant set or an acceptance gate.
inline QString cutScopeReview(WorkspaceProfile profile, const QJsonObject& scope,
                              const QJsonObject& report, bool current) {
  if (profile != WorkspaceProfile::B) return {};
  const auto tr = [](const char* text) { return QCoreApplication::translate("Fuse720CutScope", text); };
  const auto targets = scope.value(QStringLiteral("targets")).toObject();
  const auto type = targets.value(QStringLiteral("type")).toString();
  const bool automatic = type == QStringLiteral("automatic");
  const bool explicitScope = type == QStringLiteral("explicit");
  QString summary = automatic ? tr("Automatic scope: newly intersecting eligible bodies can be cut.")
                    : explicitScope ? tr("Explicit scope: only included components and their eligible bodies can be cut.")
                                    : tr("Cut scope is not yet known.");
  if (explicitScope && targets.value(QStringLiteral("included")).isArray() &&
      targets.value(QStringLiteral("included")).toArray().isEmpty())
    summary = tr("Explicit scope: no components included. This is not automatic scope.");
  if (!current || report.isEmpty()) return summary + QLatin1Char('\n') + tr("Preview not current. Wait before reviewing affected bodies.");
  if (report.value(QStringLiteral("mode")).isString() && report.value(QStringLiteral("mode")).toString() != type)
    return summary + QLatin1Char('\n') + tr("Preview scope does not match the current mode. Review after refresh.");
  const auto canCommit = report.value(QStringLiteral("can_commit"));
  if (canCommit.isBool() && !canCommit.toBool())
    return summary + QLatin1Char('\n') + tr("Preview reports that this cut cannot be committed. Review the affected rows.");
  return summary + QLatin1Char('\n') + tr("Current preview: review the listed bodies before accepting.");
}
} // namespace mitcad::fuse720
