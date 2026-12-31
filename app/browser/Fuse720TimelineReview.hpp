// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>
#include <set>
#include <string>
#include <string_view>

namespace mitcad::fuse720 {

// Presentation-only summary. The caller supplies the exact same failed and
// unacknowledged-warning flags used by the existing timeline search.
// Entries (component creation/copy etc.) are not features or issues.
struct TimelineIssueCounts {
  int failed = 0;
  int warned = 0;
  int visibleFailed = 0;
  int visibleWarned = 0;

  constexpr void add(bool entry, bool failure, bool warning, bool filtered) {
    if (entry) {
      return;
    }
    if (failure) {
      ++failed;
      if (!filtered) {
        ++visibleFailed;
      }
    } else if (warning) {
      ++warned;
      if (!filtered) {
        ++visibleWarned;
      }
    }
  }

  constexpr int total() const { return failed + warned; }
  constexpr int visible() const { return visibleFailed + visibleWarned; }
  constexpr int hidden() const { return total() - visible(); }
  constexpr bool canReviewScope(bool readOnly) const { return !readOnly && visible() > 0; }
  constexpr bool canReviewAll(bool readOnly) const { return !readOnly && hidden() > 0; }
};

// Read-only inspectors use a single real feature, never a component entry
// or an ambiguous multi-selection. Keep the command's read-only lock intact.
constexpr bool canInspectDependencies(bool profileB, bool readOnly, int count, bool feature) {
  return profileB && !readOnly && count == 1 && feature;
}

// This is only an ephemeral UI snapshot lease, not a model revision,
// document identity, or permission to apply an edit. Even a lightweight
// timeline refresh invalidates an open inspection action.
constexpr bool sameTimelineReadEpoch(std::uint64_t opened, std::uint64_t shown) {
  return opened == shown;
}

// DocumentSnapshot::marker and Feature::index count actual feature rows,
// unlike markerPosition() which includes non-feature timeline entries.
enum class ShownMarkerPlacement { Unknown, Before, AtOrAfter };
constexpr ShownMarkerPlacement shownMarkerPlacement(int index, int marker, int featureCount) {
  if (marker < 0 || marker > featureCount || index < 0 || index >= featureCount) {
    return ShownMarkerPlacement::Unknown;
  }
  return index < marker ? ShownMarkerPlacement::Before : ShownMarkerPlacement::AtOrAfter;
}

// The model provides unique ordered IDs; this set is validation only, not a
// second dependency graph. A malformed answer cannot become a false "none".
class DependencyReadIds {
public:
  explicit DependencyReadIds(std::string_view target) : m_target(target) {}
  bool add(std::string_view uid) {
    if (!m_valid || uid.empty() || uid == std::string_view(m_target) ||
        !m_seen.emplace(uid).second) {
      m_valid = false;
      return false;
    }
    return true;
  }
  bool valid() const { return m_valid && !m_target.empty(); }

private:
  std::string m_target;
  std::set<std::string> m_seen;
  bool m_valid = true;
};

} // namespace mitcad::fuse720
