// SPDX-License-Identifier: MIT
#pragma once

#include <functional>
#include <utility>

#include <QCoreApplication>
#include <QGridLayout>
#include <QLabel>
#include <QString>
#include <QToolButton>
#include <QWidget>

#include "Fuse720WorkspaceProfile.hpp"
#include "SelectionScope.hpp"

namespace mitcad::fuse720 {

// B-only authoring shortcut. Existing scope owns all actual pick decisions,
// including Shift expansion. Presets never select items or execute commands.
enum class SketchPreset { Curves, Dimensions, Constraints, Profiles };

struct SketchPresetOption {
  SketchPreset preset;
  const char* id;
  const char* label;
};

inline constexpr SketchPresetOption sketchPresetOptions[] = {
    {SketchPreset::Curves, "curves", QT_TRANSLATE_NOOP("Fuse720SketchPresets", "Curves + points")},
    {SketchPreset::Dimensions, "dimensions", QT_TRANSLATE_NOOP("Fuse720SketchPresets", "Dimensions")},
    {SketchPreset::Constraints, "constraints", QT_TRANSLATE_NOOP("Fuse720SketchPresets", "Constraints")},
    {SketchPreset::Profiles, "profiles", QT_TRANSLATE_NOOP("Fuse720SketchPresets", "Profiles")},
};

inline bool sketchPresetAvailable(WorkspaceProfile profile, const SelectionScope* scope) {
  return profile == WorkspaceProfile::B && scope && scope->name() == QStringLiteral("sketch") &&
         scope->has(FilterRow::SketchGeometry) && scope->has(FilterRow::ConstructionGeometry) &&
         scope->has(FilterRow::ProjectedGeometry) && scope->has(FilterRow::Dimensions) &&
         scope->has(FilterRow::Constraints) && scope->has(FilterRow::Profiles);
}

inline bool presetIncludes(SketchPreset preset, FilterRow row) {
  switch (preset) {
  case SketchPreset::Curves:
    return row == FilterRow::SketchGeometry || row == FilterRow::ConstructionGeometry ||
           row == FilterRow::ProjectedGeometry;
  case SketchPreset::Dimensions:
    return row == FilterRow::Dimensions;
  case SketchPreset::Constraints:
    return row == FilterRow::Constraints;
  case SketchPreset::Profiles:
    return row == FilterRow::Profiles;
  }
  return false;
}

inline bool applySketchPreset(WorkspaceProfile profile, SelectionScope* scope, SketchPreset preset) {
  if (!sketchPresetAvailable(profile, scope)) {
    return false;
  }
  bool changed = false;
  for (const auto row : scope->rows()) {
    const auto next = presetIncludes(preset, row) ? FilterState::Window : FilterState::Off;
    if (scope->state(row) != next) {
      scope->setState(row, next);
      changed = true;
    }
  }
  return changed;
}

// The constructor does not touch the scope. On every click re-acquire the
// current context (the panel may have become Project/Intersect meanwhile).
inline QWidget* makeSketchPresetControl(WorkspaceProfile profile,
                                        std::function<SelectionScope*()> scope,
                                        std::function<void(const QString&)> onChanged,
                                        QWidget* parent = nullptr) {
  if (profile != WorkspaceProfile::B) {
    return nullptr;
  }
  auto* container = new QWidget(parent);
  container->setObjectName(QStringLiteral("fuse720SketchSelectionPresets"));
  auto* grid = new QGridLayout(container);
  grid->setContentsMargins(0, 0, 0, 4);
  grid->setSpacing(4);
  auto* label = new QLabel(QCoreApplication::translate("Fuse720SketchPresets", "Limit normal selection to:"));
  label->setWordWrap(true);
  grid->addWidget(label, 0, 0, 1, 2);
  for (int i = 0; i < 4; ++i) {
    const auto option = sketchPresetOptions[i];
    auto* button = new QToolButton;
    button->setObjectName(QStringLiteral("fuse720SketchPreset_") + QString::fromLatin1(option.id));
    button->setText(QCoreApplication::translate("Fuse720SketchPresets", option.label));
    button->setAccessibleName(button->text());
    button->setToolTip(QCoreApplication::translate(
        "Fuse720SketchPresets",
        "Allow this category for clicks and window selection; turn other rows off. Existing Shift-click expansion still applies. Use Reset to Defaults to restore the normal filter."));
    button->setAutoRaise(true);
    button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    grid->addWidget(button, i / 2 + 1, i % 2);
    QObject::connect(button, &QToolButton::clicked, container, [profile, scope, onChanged, option] {
      if (applySketchPreset(profile, scope ? scope() : nullptr, option.preset) && onChanged) {
        onChanged(QStringLiteral("preset ") + QString::fromLatin1(option.id));
      }
    });
  }
  return container;
}

} // namespace mitcad::fuse720