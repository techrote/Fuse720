// SPDX-License-Identifier: MIT
#pragma once

#include <string_view>

namespace mitcad::fuse720 {

// The profile is a presentation policy, never a different command engine.
// A is the unchanged baseline. C is deliberately not defined.
enum class WorkspaceProfile { A, B };

constexpr WorkspaceProfile workspaceProfile(std::string_view name) {
  return name == "B" ? WorkspaceProfile::B : WorkspaceProfile::A;
}

constexpr const char* workspaceProfileName(WorkspaceProfile profile) {
  return profile == WorkspaceProfile::B ? "B" : "A";
}

// A nonempty launch override wins, even if unrecognized. Invalid values have
// always fallen back to A; a normal launch (no override) uses the preference.
constexpr WorkspaceProfile launchWorkspaceProfile(std::string_view saved, std::string_view overrideName) {
  return workspaceProfile(overrideName.empty() ? saved : overrideName);
}

inline constexpr const char* workspaceProfileSettingsKey = "fuse720/workspaceProfile";

constexpr const char* layoutSettingsKey(WorkspaceProfile profile) {
  return profile == WorkspaceProfile::B ? "fuse720/profileB/commandLayout/user" : "commandLayout/user";
}

constexpr const char* legacyPinsGroup(WorkspaceProfile profile) {
  return profile == WorkspaceProfile::B ? "fuse720/profileB/toolbarPins" : "toolbarPins";
}

struct ButtonRule {
  std::string_view tab;
  std::string_view group;
  std::string_view command;
  bool button;
};

// The first B slice foregrounds history-based enclosure workflows: creation,
// complex profile extrusions and common split/boolean operations. The menus,
// existing grouping, context actions, command IDs and engine remain untouched.
// Less frequently used commands remain in their original group menus.
inline constexpr ButtonRule workspaceBRules[] = {
    {"SOLID", "CREATE", "solid.revolve", false},
    {"SOLID", "CREATE", "solid.sweep", true},
    {"SOLID", "CREATE", "solid.loft", true},
    {"SOLID", "MODIFY", "solid.knurl", false},
    {"SOLID", "MODIFY", "solid.combine", true},
    {"SOLID", "MODIFY", "solid.split_body", true},
};

constexpr bool profileButton(WorkspaceProfile profile, std::string_view tab,
                             std::string_view group, std::string_view id, bool original) {
  if (profile == WorkspaceProfile::B) {
    for (const auto& rule : workspaceBRules) {
      if (rule.tab == tab && rule.group == group && rule.command == id) {
        return rule.button;
      }
    }
  }
  return original;
}

} // namespace mitcad::fuse720
