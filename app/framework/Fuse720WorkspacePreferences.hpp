// SPDX-License-Identifier: MIT
#pragma once

#include <QByteArray>
#include <QSettings>
#include <QString>
#include <QtGlobal>

#include "Fuse720WorkspaceProfile.hpp"

namespace mitcad::fuse720 {

// The preference lives alongside, not inside, either profile's layout layer.
// The overloads permit testing with an isolated INI store.
inline WorkspaceProfile savedWorkspaceProfile(const QSettings& settings) {
  return workspaceProfile(settings.value(QString::fromLatin1(workspaceProfileSettingsKey)).toString().toStdString());
}

inline WorkspaceProfile savedWorkspaceProfile() {
  const QSettings settings;
  return savedWorkspaceProfile(settings);
}

inline void saveWorkspaceProfile(QSettings& settings, WorkspaceProfile profile) {
  settings.setValue(QString::fromLatin1(workspaceProfileSettingsKey), QString::fromLatin1(workspaceProfileName(profile)));
}

inline void saveWorkspaceProfile(WorkspaceProfile profile) {
  QSettings settings;
  saveWorkspaceProfile(settings, profile);
}

// Read the override once. It is a launch-only testing/developer option, never
// stored as the user's preference. An empty value is the same as unset.
inline const QByteArray& workspaceProfileOverride() {
  static const QByteArray value = qgetenv("FUSE720_UI_PROFILE");
  return value;
}

inline WorkspaceProfile nextWorkspaceProfile() {
  return launchWorkspaceProfile(workspaceProfileName(savedWorkspaceProfile()),
                                workspaceProfileOverride().constData());
}

// Frozen once, before the first window; every CommandLayoutStore read/write
// remains in that profile even when Preferences queues a different next start.
inline WorkspaceProfile activeWorkspaceProfile() {
  static const auto profile = nextWorkspaceProfile();
  return profile;
}

} // namespace mitcad::fuse720
