// SPDX-License-Identifier: MIT
#include <cstdio>
#include <cstdlib>
#include <QApplication>
#include <QToolButton>
#include "../../framework/Fuse720SketchSelectionPresets.hpp"

namespace mitcad {
// Row-only witness. Any call here is an unexpected test escape to the
// unrelated feature-curve classification path, not a simulated result.
bool isFeatureCurve(const SelectionItem&) { std::fprintf(stderr, "Unexpected feature-curve classification\n"); std::abort(); }
}

using namespace mitcad;
using namespace mitcad::fuse720;

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  int failures = 0, checks = 0, changes = 0;
  auto check = [&](bool ok, const char* description) {
    ++checks;
    if (!ok) { ++failures; std::fprintf(stderr, "FAIL: %s\n", description); }
  };
  auto sketch = SelectionScope::sketch();
  auto project = SelectionScope::project();
  auto intersect = SelectionScope::intersect();
  SelectionScope* current = &sketch;
  QString last;
  auto notify = [&](const QString& text) { ++changes; last = text; };
  auto provider = [&] { return current; };
  QWidget parent;
  check(makeSketchPresetControl(WorkspaceProfile::A, provider, notify, &parent) == nullptr, "A has no shortcut");
  check(makeSketchPresetControl(workspaceProfile("C"), provider, notify, &parent) == nullptr, "undefined C stays A");
  auto* control = makeSketchPresetControl(WorkspaceProfile::B, provider, notify, &parent);
  check(control != nullptr && sketch.isDefault() && changes == 0, "B construction leaves default unchanged");
  check(sketchPresetAvailable(WorkspaceProfile::B, current), "sketch context available");
  auto button = [&](const char* name) {
    return control->findChild<QToolButton*>(QStringLiteral("fuse720SketchPreset_") + QString::fromLatin1(name));
  };
  check(button("curves") && button("dimensions") && button("constraints") && button("profiles"), "four real preset buttons");
  check(button("curves")->text() == QStringLiteral("Curves + points"), "honest geometry category label");
  button("dimensions")->click();
  check(last == QStringLiteral("preset dimensions") && changes == 1, "dimension click callback once");
  check(sketch.state(FilterRow::Dimensions) == FilterState::Window, "dimensions window enabled");
  check(!sketch.allows(FilterRow::Constraints, false, false) && !sketch.allows(FilterRow::Profiles, true, false), "constraint/profile excluded");
  check(sketch.allows(FilterRow::SketchGeometry, false, true), "Shift click original expansion untouched");
  check(!sketch.allows(FilterRow::SketchGeometry, true, true), "window never expands");
  button("dimensions")->click();
  check(changes == 1, "idempotent preset does not notify");
  button("curves")->click();
  check(changes == 2 && sketch.allows(FilterRow::SketchGeometry, true, false) &&
          sketch.allows(FilterRow::ConstructionGeometry, true, false) &&
          sketch.allows(FilterRow::ProjectedGeometry, true, false), "all three sketch curve kinds");
  check(!sketch.allows(FilterRow::VisibleEdges, false, false) &&
          !sketch.allows(FilterRow::OccludedEdges, false, false) &&
          !sketch.allows(FilterRow::Dimensions, false, false), "unrelated edges/dimensions excluded");
  button("constraints")->click();
  check(changes == 3 && sketch.allows(FilterRow::Constraints, true, false) &&
          !sketch.allows(FilterRow::Dimensions, true, false), "constraints independent of dimensions");
  button("profiles")->click();
  check(changes == 4 && sketch.allows(FilterRow::Profiles, true, false) &&
          !sketch.allows(FilterRow::Constraints, false, false), "profiles only");
  check(!sketch.isDefault(), "preset changes scope not its defaults");
  const auto before = sketch.describe();
  current = &project;
  check(!sketchPresetAvailable(WorkspaceProfile::B, current), "Project context not available");
  const auto projectBefore = project.describe();
  button("curves")->click();
  check(project.describe() == projectBefore && sketch.describe() == before && changes == 4, "stale button cannot edit Project");
  current = &intersect;
  const auto intersectBefore = intersect.describe();
  button("profiles")->click();
  check(intersect.describe() == intersectBefore && changes == 4, "stale button cannot edit Intersect");
  current = nullptr;
  button("curves")->click();
  check(changes == 4, "null scope safe");
  auto incomplete = SelectionScope(QStringLiteral("sketch"), {{FilterRow::SketchGeometry, FilterState::Off}});
  current = &incomplete;
  button("dimensions")->click();
  check(!sketchPresetAvailable(WorkspaceProfile::B, current) &&
          incomplete.isDefault() && changes == 4, "incomplete sketch context fails closed");
  current = &sketch;
  sketch.reset();
  check(sketch.isDefault() && sketch.state(FilterRow::Dimensions) == FilterState::Click &&
          sketch.state(FilterRow::SketchGeometry) == FilterState::Window, "original reset exact");
  sketch.cycle(FilterRow::VisibleEdges);
  check(sketch.state(FilterRow::VisibleEdges) == FilterState::Window, "manual row cycling unchanged");
  button("curves")->click();
  check(changes == 5 && sketch.state(FilterRow::VisibleEdges) == FilterState::Off, "preset follows explicit user request");
  std::printf("%d/%d native Qt checks passed\n", checks - failures, checks);
  return failures ? 1 : 0;
}