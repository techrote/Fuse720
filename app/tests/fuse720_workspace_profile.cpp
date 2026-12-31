// SPDX-License-Identifier: MIT
#include "../framework/Fuse720WorkspaceProfile.hpp"
#include "../browser/Fuse720TimelineReview.hpp"

#include <cassert>
#include <iostream>
#include <set>
#include <string>
#include <tuple>

using namespace mitcad::fuse720;

int main() {
  assert(workspaceProfile("") == WorkspaceProfile::A);
  assert(workspaceProfile("A") == WorkspaceProfile::A);
  assert(workspaceProfile("B") == WorkspaceProfile::B);
  assert(workspaceProfile("C") == WorkspaceProfile::A);
  assert(workspaceProfile("invalid") == WorkspaceProfile::A);
  assert(launchWorkspaceProfile("", "") == WorkspaceProfile::A);
  assert(launchWorkspaceProfile("A", "") == WorkspaceProfile::A);
  assert(launchWorkspaceProfile("B", "") == WorkspaceProfile::B);
  assert(launchWorkspaceProfile("C", "") == WorkspaceProfile::A);
  assert(launchWorkspaceProfile("B", "A") == WorkspaceProfile::A);
  assert(launchWorkspaceProfile("A", "B") == WorkspaceProfile::B);
  assert(launchWorkspaceProfile("B", "C") == WorkspaceProfile::A);
  assert(launchWorkspaceProfile("B", "invalid") == WorkspaceProfile::A);
  assert(workspaceProfile(workspaceProfileName(WorkspaceProfile::A)) == WorkspaceProfile::A);
  assert(workspaceProfile(workspaceProfileName(WorkspaceProfile::B)) == WorkspaceProfile::B);
  assert(std::string_view(workspaceProfileSettingsKey) != layoutSettingsKey(WorkspaceProfile::A));
  assert(std::string_view(workspaceProfileSettingsKey) != layoutSettingsKey(WorkspaceProfile::B));
  assert(std::string_view(layoutSettingsKey(WorkspaceProfile::A)) == "commandLayout/user");
  assert(std::string_view(layoutSettingsKey(WorkspaceProfile::B)) != layoutSettingsKey(WorkspaceProfile::A));
  assert(std::string_view(legacyPinsGroup(WorkspaceProfile::A)) == "toolbarPins");
  assert(std::string_view(legacyPinsGroup(WorkspaceProfile::B)) != legacyPinsGroup(WorkspaceProfile::A));

  // Review accounting follows feature flags and the scope, never entries.
  TimelineIssueCounts issues;
  assert(!issues.canReviewScope(false) && !issues.canReviewAll(false));
  issues.add(true, true, true, false); // an entry cannot be an issue
  issues.add(false, false, false, true); // no warning, e.g. acknowledged
  assert(issues.total() == 0);
  issues.add(false, true, true, false); // failed wins, never double counted
  issues.add(false, false, true, false);
  issues.add(false, true, false, true);
  issues.add(false, false, true, true);
  assert(issues.failed == 2 && issues.warned == 2);
  assert(issues.visibleFailed == 1 && issues.visibleWarned == 1);
  assert(issues.total() == 4 && issues.visible() == 2 && issues.hidden() == 2);
  assert(issues.canReviewScope(false) && issues.canReviewAll(false));
  assert(!issues.canReviewScope(true) && !issues.canReviewAll(true));
  TimelineIssueCounts hiddenOnly;
  hiddenOnly.add(false, true, false, true);
  assert(!hiddenOnly.canReviewScope(false) && hiddenOnly.canReviewAll(false));
  TimelineIssueCounts visibleOnly;
  visibleOnly.add(false, false, true, false);
  assert(visibleOnly.canReviewScope(false) && !visibleOnly.canReviewAll(false));

  // Inspection is B-only, for one real feature, not the read-only mode.
  assert(canInspectDependencies(true, false, 1, true));
  assert(!canInspectDependencies(false, false, 1, true));
  assert(!canInspectDependencies(true, true, 1, true));
  assert(!canInspectDependencies(true, false, 0, true));
  assert(!canInspectDependencies(true, false, 2, true));
  assert(!canInspectDependencies(true, false, 1, false));
  // Any rendered snapshot replacement invalidates a menu action even
  // when the visible feature UID and marker happen to be unchanged.
  assert(sameTimelineReadEpoch(42, 42));
  assert(!sameTimelineReadEpoch(42, 43));
  assert(shownMarkerPlacement(0, 0, 3) == ShownMarkerPlacement::AtOrAfter);
  assert(shownMarkerPlacement(0, 1, 3) == ShownMarkerPlacement::Before);
  assert(shownMarkerPlacement(1, 1, 3) == ShownMarkerPlacement::AtOrAfter);
  assert(shownMarkerPlacement(2, 3, 3) == ShownMarkerPlacement::Before);
  assert(shownMarkerPlacement(-1, 2, 3) == ShownMarkerPlacement::Unknown);
  assert(shownMarkerPlacement(3, 2, 3) == ShownMarkerPlacement::Unknown);
  assert(shownMarkerPlacement(0, -1, 3) == ShownMarkerPlacement::Unknown);
  assert(shownMarkerPlacement(2, 4, 3) == ShownMarkerPlacement::Unknown);
  assert(shownMarkerPlacement(0, 0, 0) == ShownMarkerPlacement::Unknown);
  DependencyReadIds ids("F1");
  assert(ids.valid() && ids.add("F8") && ids.add("F3") && ids.valid());
  assert(!ids.add("F8") && !ids.valid() && !ids.add("F9"));
  DependencyReadIds self("F1");
  assert(!self.add("F1") && !self.valid());
  DependencyReadIds blank("F1");
  assert(!blank.add("") && !blank.valid());
  assert(!DependencyReadIds("").valid());

  // Feed every actual top-level command in default.json as tab/group/id/button.
  // Reject stale or redundant rules, and verify untouched profile A for all.
  std::set<std::tuple<std::string, std::string, std::string>> changed;
  std::string tab, group, command;
  int button;
  int seen = 0;
  while (std::cin >> tab >> group >> command >> button) {
    // Group names are escaped by the caller (spaces become underscores).
    assert(button == 0 || button == 1);
    const bool original = button != 0;
    assert(profileButton(WorkspaceProfile::A, tab, group, command, original) == original);
    const bool b = profileButton(WorkspaceProfile::B, tab, group, command, original);
    if (b != original) {
      assert(changed.emplace(tab, group, command).second);
    }
    ++seen;
  }
  assert(seen > 100);
  assert(changed.size() == sizeof(workspaceBRules) / sizeof(workspaceBRules[0]));
  for (const auto& rule : workspaceBRules) {
    assert(changed.count({std::string(rule.tab), std::string(rule.group), std::string(rule.command)}) == 1);
  }
  std::cout << "A unchanged across " << seen << " real command entries; B changes " << changed.size()
            << " button placements, with distinct layout and pin settings; timeline review accounting passed.\n";
}
