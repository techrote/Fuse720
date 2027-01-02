// SPDX-License-Identifier: MIT
#pragma once
#include "BrowserPanel.hpp"

namespace mitcad {

// Only scope body-producing feature rows that have a real output at
// every selected placement. Modifier/command-only features retain their
// established definition-wide selection behavior. Empty occurrence is a
// meaningful root path; nested paths are compared exactly, not by suffix.
inline BrowserFeaturePlacements selectedBrowserFeaturePlacements(const QVector<BrowserNode>& rows,
                                                                  const QVector<BrowserNode>& outputs) {
  BrowserFeaturePlacements wanted;
  for (const BrowserNode& row : rows)
    if (row.type == BrowserNode::Type::Feature)
      wanted[row.uid].insert(row.occurrence);
  BrowserFeaturePlacements actual;
  for (const BrowserNode& row : outputs)
    if (row.type == BrowserNode::Type::Body)
      actual[row.uid.section(QLatin1Char('.'), 0, 0)].insert(row.occurrence);
  BrowserFeaturePlacements result;
  for (auto it=wanted.cbegin(); it!=wanted.cend(); ++it) {
    const auto paths=actual.constFind(it.key());
    if (paths==actual.cend()) continue;
    bool complete=true;
    for (const QString& path : it.value())
      if (!paths.value().contains(path)) { complete=false; break; }
    if (complete) result.insert(it.key(), it.value());
  }
  return result;
}

inline bool browserFeaturePlacementMatches(const BrowserFeaturePlacements& placements,
                                           const QString& uid, const QString& occurrence) {
  const auto scope=placements.constFind(uid);
  return scope==placements.cend() || scope.value().contains(occurrence);
}

inline QString browserFeaturePlacementKey(const BrowserFeaturePlacements& placements,
                                          const QString& uid, const QString& occurrence) {
  return placements.contains(uid) ? uid+QLatin1Char('|')+occurrence : uid;
}

} // namespace mitcad
