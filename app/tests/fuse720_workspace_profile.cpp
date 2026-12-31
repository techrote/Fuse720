// SPDX-License-Identifier: MIT
#include "../framework/Fuse720WorkspaceProfile.hpp"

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
            << " button placements, with distinct layout and pin settings.\n";
}
