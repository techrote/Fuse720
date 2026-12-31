// SPDX-License-Identifier: MIT
#pragma once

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

} // namespace mitcad::fuse720
