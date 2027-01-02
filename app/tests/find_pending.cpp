// SPDX-License-Identifier: MIT
#include "UnitTests.hpp"
#include "browser/FindDialog.hpp"
#include "framework/InputTurn.hpp"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QEventLoop>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableView>
#include <QTimer>
#include <cstdio>

namespace {
int findPendingTests() {
  int failures = 0;
  const auto check = [&](bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
  };
  mitcad::DocumentSnapshot snapshot;
  snapshot.key = "fixture";
  mitcad::DocumentSnapshot::Component root;
  root.uid = "C0"; root.name = "Root"; root.bodies = {"F1.b0", "F2.b0"};
  snapshot.components.append(root);
  mitcad::DocumentSnapshot::Body bolt, plate;
  bolt.uid = "F1.b0"; bolt.name = "Bolt"; bolt.component = "C0";
  plate.uid = "F2.b0"; plate.name = "Plate"; plate.component = "C0"; plate.visible = false;
  snapshot.bodies.insert(bolt.uid, bolt);
  snapshot.bodies.insert(plate.uid, plate);
  mitcad::FindDialog dialog;
  dialog.setSnapshot(snapshot);
  dialog.setText("Bolt");
  auto* line = dialog.findChild<QLineEdit*>();
  auto* table = dialog.findChild<QTableView*>();
  auto* combo = dialog.findChild<QComboBox*>();
  QPushButton* show = nullptr; QPushButton* hide = nullptr;
  for (auto* b : dialog.findChildren<QPushButton*>()) {
    if (b->text() == "Show") show = b;
    if (b->text() == "Hide") hide = b;
  }
  if (!line || !table || !combo || !show || !hide) return 1;
  int actions = 0;
  QObject::connect(&dialog, &mitcad::FindDialog::hideRequested, [&] { ++actions; });
  const auto wait = [] { QEventLoop loop; QTimer::singleShot(330, &loop, &QEventLoop::quit); loop.exec(); };
  const auto target = [&](const QString& uid) { auto x = dialog.targets(); return x.size() == 1 && x[0].uid == uid; };
  check(target(bolt.uid) && hide->isEnabled(), "ready exact Bolt");
  line->setText("Plate");
  hide->click();
  check(actions == 0 && !hide->isEnabled() && !show->isEnabled() && !table->isEnabled(), "pending query blocks stale action");
  check(dialog.targets().isEmpty() && dialog.selected().isEmpty(), "pending getters refuse old rows");
  wait();
  check(target(plate.uid) && hide->isEnabled() && table->isEnabled(), "debounced query restores exact Plate");
  hide->click();
  check(actions == 1, "one deliberate current hide request");
  combo->setCurrentIndex(1);
  check(dialog.targets().isEmpty() && !hide->isEnabled(), "pending visibility filter refuses hidden Plate");
  wait();
  check(dialog.targets().isEmpty() && !hide->isEnabled(), "visible-only excludes Plate");
  combo->setCurrentIndex(0);
  wait();
  table->selectRow(0);
  line->setText("Plat");
  wait();
  check(dialog.selected().size() == 1 && dialog.selected()[0].uid == plate.uid, "surviving selected identity retained");
  bool held = true;
  auto previous = mitcad::windowModel().held;
  mitcad::windowModel().held = [&](const QWidget*) { return held; };
  int propertyReads = 0;
  dialog.setPropertySearch([&](const QString&, QString*) -> std::optional<QSet<QString>> {
    ++propertyReads; return QSet<QString>{bolt.uid};
  });
  dialog.setText("Mass > 1");
  check(propertyReads == 0 && dialog.targets().isEmpty() && !hide->isEnabled(), "synchronous search waits for held model");
  wait();
  check(propertyReads == 0 && dialog.targets().isEmpty(), "pending remains refused during hold");
  held = false;
  wait();
  check(propertyReads == 1 && target(bolt.uid) && hide->isEnabled(), "property query resumes once when readable");
  mitcad::windowModel().held = previous;
  // Property callback can yield to a newer search, which owns the result.
  dialog.setPropertySearch([&](const QString&, QString*) -> std::optional<QSet<QString>> {
    dialog.setText("Plate");
    return QSet<QString>{bolt.uid};
  });
  dialog.setText("Mass > 2");
  check(target(plate.uid) && hide->isEnabled(), "nested newer search wins over older property answer");
  line->setText("Bolt");
  mitcad::FindResult current;
  check(!dialog.current(&current), "pending current row refuses stale reveal");
  wait();
  check(target(bolt.uid), "latest ordinary query resumes");
  return failures;
}
}
MITCAD_UNIT_TEST(findPendingTests);
