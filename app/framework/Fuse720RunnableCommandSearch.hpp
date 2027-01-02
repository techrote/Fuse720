// SPDX-License-Identifier: MIT
#pragma once
#include <QCheckBox>
#include <QCoreApplication>
#include <QSignalBlocker>
#include <QWidget>
#include "CommandSearchRank.hpp"
#include "Fuse720WorkspaceProfile.hpp"

namespace mitcad::fuse720 {

// Presentation-only projection of the original ranked listing. Preserve
// its mode hint and initial selection. Hiding a stronger unavailable match
// must not make Enter silently run a weaker one. Registry indexes stay intact.
inline search::Listing runnableSearchListing(const search::Listing& stock,
                                             const std::vector<search::Candidate>& candidates,
                                             bool onlyRunnable) {
  if (!onlyRunnable) return stock;
  search::Listing out;
  out.hint = stock.hint;
  for (int row = 0; row < static_cast<int>(stock.rows.size()); ++row) {
    const int index = stock.rows[static_cast<size_t>(row)];
    if (index < 0 || static_cast<size_t>(index) >= candidates.size() ||
        !candidates[static_cast<size_t>(index)].enabled) continue;
    if (stock.current == row && stock.hint.isEmpty()) {
      out.current = static_cast<int>(out.rows.size());
    }
    out.rows.push_back(index);
  }
  if (out.rows.empty() && out.hint.isEmpty()) {
    out.hint = QCoreApplication::translate(
        "Fuse720RunnableSearch", "No runnable matches. Clear Runnable only to search all commands.");
  }
  return out;
}

inline QCheckBox* makeRunnableSearchControl(WorkspaceProfile profile, QWidget* parent) {
  if (profile != WorkspaceProfile::B) return nullptr;
  auto* control = new QCheckBox(QCoreApplication::translate("Fuse720RunnableSearch", "Runnable only"), parent);
  control->setObjectName(QStringLiteral("fuse720RunnableCommandSearch"));
  control->setAccessibleName(control->text());
  control->setToolTip(QCoreApplication::translate(
      "Fuse720RunnableSearch",
      "Temporarily hide commands that cannot run now. Clear to see mode hints and other unavailable commands. "
      "Does not enable a command or change its shortcut."));
  control->hide();
  return control;
}

// Every ordinary search starts unfiltered, never changes Recent Commands or
// persistent preferences. Signal blocking avoids a stale query refill.
inline void prepareRunnableSearch(QCheckBox* control, bool recent) {
  if (control) {
    const QSignalBlocker block(control);
    control->setChecked(false);
    control->setVisible(!recent);
  }
}
inline bool usesRunnableSearch(const QCheckBox* control, bool recent) {
  return control && !recent && control->isChecked();
}

} // namespace mitcad::fuse720
