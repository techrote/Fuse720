// SPDX-License-Identifier: MIT
#pragma once

#include "Fuse720WorkspaceProfile.hpp"

#include <QJsonObject>
#include <QKeyEvent>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QString>
#include <QTreeWidget>

namespace mitcad::fuse720 {

inline bool moveTargetSearchEnabled(WorkspaceProfile profile) {
  return profile == WorkspaceProfile::B;
}

// Searching is not approval to move. A dialog ordinarily routes Return to
// its default button; consume it while editing the search text.
class MoveTargetSearchEdit : public QLineEdit {
public:
  using QLineEdit::QLineEdit;
protected:
  void keyPressEvent(QKeyEvent* event) override {
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
      event->accept();
      return;
    }
    QLineEdit::keyPressEvent(event);
  }
};

struct MoveTargetMatches {
  int matches = 0;
  int total = 0;
  bool selectionChanged = false;
};

// Filter only what the dialog already knows. The stored model rows,
// eligibility, order, and disabled explanatory lines are not altered.
// Keep nonmatching ancestors of matches as hierarchy context.
inline MoveTargetMatches filterMoveTargets(QTreeWidget& tree, const QString& text, int reasonRole) {
  const QString query = text.trimmed();
  MoveTargetMatches result;
  auto* before = tree.currentItem();
  bool keepCurrent = false;
  const QSignalBlocker blocked(&tree);
  const auto visit = [&](auto&& self, QTreeWidgetItem* item) -> bool {
    const auto row = item->data(0, Qt::UserRole).toJsonObject();
    const bool direct = query.isEmpty() ||
                        row.value(QStringLiteral("name")).toString().contains(query, Qt::CaseInsensitive) ||
                        row.value(QStringLiteral("path")).toString().contains(query, Qt::CaseInsensitive);
    ++result.total;
    if (direct)
      ++result.matches;
    bool descendant = false;
    for (int i = 0; i < item->childCount(); ++i) {
      auto* child = item->child(i);
      if (!child->data(0, reasonRole).toBool())
        descendant = self(self, child) || descendant;
    }
    const bool visible = direct || descendant;
    item->setHidden(!visible);
    for (int i = 0; i < item->childCount(); ++i) {
      auto* child = item->child(i);
      if (child->data(0, reasonRole).toBool()) {
        child->setHidden(!visible);
        if (child == before && direct)
          keepCurrent = true;
      }
    }
    if (!query.isEmpty() && descendant)
      item->setExpanded(true);
    if (item == before && direct)
      keepCurrent = true;
    return visible;
  };
  for (int i = 0; i < tree.topLevelItemCount(); ++i)
    visit(visit, tree.topLevelItem(i));

  // Filtering must not automatically choose any other destination. An
  // explicitly selected nonmatching row also clears if retained as context.
  if (!keepCurrent) {
    tree.clearSelection();
    tree.setCurrentItem(nullptr);
  } else if (tree.currentItem() != before) {
    tree.setCurrentItem(before);
  }
  result.selectionChanged = before != tree.currentItem();
  return result;
}

} // namespace mitcad::fuse720
