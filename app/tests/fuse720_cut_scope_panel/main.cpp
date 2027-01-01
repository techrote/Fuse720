// SPDX-License-Identifier: MIT
#include "../../framework/CutTargetsPanel.hpp"
#include "../../framework/Fuse720WorkspacePreferences.hpp"

#include <QApplication>
#include <QJsonArray>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <iostream>

using namespace mitcad;

static QJsonObject id(const QString& component, const QString& occurrence) {
  return {{"component", component}, {"occurrence", occurrence}};
}
static QJsonObject scope(const QString& mode, const QJsonArray& members = {}, const QJsonArray& bodies = {}) {
  return {{"targets", QJsonObject{{"type", mode}, {mode == "automatic" ? "excluded" : "included", members},
                                 {"excluded_bodies", bodies}}}};
}
static QJsonObject body(const QString& uid, bool checked) {
  return {{"body", uid}, {"name", uid}, {"checked", checked}};
}
static QJsonObject report(bool checked, const QString& mode = "automatic") {
  auto a = id("A", "OA");
  a.insert("eligible", true);
  a.insert("intersects", true);
  a.insert("checked", checked);
  a.insert("bodies", QJsonArray{body("A1", checked), body("A2", false)});
  a.insert("reason", QStringLiteral("Body reason\n[placed: {\"places\":[{\"kind\":\"point\",\"point\":[1,2,3]}]}]"));
  auto c = id("C", "OC");
  c.insert("eligible", false);
  c.insert("intersects", true);
  c.insert("checked", false);
  c.insert("joint_motion", true);
  c.insert("bodies", QJsonArray{body("C1", false), body("C2", false)});
  return {{"mode", mode}, {"can_commit", true}, {"selected_components", checked ? 1 : 0},
          {"selected_bodies", checked ? 1 : 0}, {"rows", QJsonArray{a, c}}};
}

int main(int argc, char** argv) {
  if (argc != 2 || (QString::fromLocal8Bit(argv[1]) != "A" && QString::fromLocal8Bit(argv[1]) != "B"))
    return 2;
  qputenv("FUSE720_UI_PROFILE", QByteArray(argv[1]));
  QApplication app(argc, argv);
  QTemporaryDir settings;
  if (!settings.isValid()) return 2;
  QCoreApplication::setOrganizationName("Fuse720CutScopePanelWitness");
  QCoreApplication::setApplicationName("Fuse720CutScopePanelWitness");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
  int passed = 0, failed = 0;
  const auto check = [&](bool value, const char* name) {
    if (value) { ++passed; std::cout << "PASS " << name << std::endl; }
    else { ++failed; std::cerr << "FAIL " << name << std::endl; }
  };
  const bool bProfile = QString::fromLocal8Bit(argv[1]) == "B";
  const QJsonObject initial = scope("automatic");
  const QJsonObject changed = scope("automatic", QJsonArray{id("A", "OA")});
  const QJsonObject explicitEmpty = scope("explicit");
  CutTargetsPanel panel;
  panel.resize(520, 400);
  panel.show();
  QApplication::processEvents();
  auto* tree = panel.findChild<QTreeWidget*>("cut_targets_list");
  auto* all = panel.findChild<QPushButton*>("cut_targets_all");
  auto* none = panel.findChild<QPushButton*>("cut_targets_none");
  auto* review = panel.findChild<QLabel*>("fuse720_cut_scope_review");
  if (!tree || !all || !none) return 3;
  check((review != nullptr) == bProfile, "A/B presentation profile");
  QSignalSpy edits(&panel, &CutTargetsPanel::scopeChanged);
  Selection highlight;
  QJsonArray places;
  QObject::connect(&panel, &CutTargetsPanel::highlightChanged, &panel,
                   [&](const Selection& items) { highlight = items; });
  QObject::connect(&panel, &CutTargetsPanel::placesHovered, &panel,
                   [&](const QJsonArray& value) { places = value; });
  const auto interactive = [&] { return tree->isEnabled() && all->isEnabled() && none->isEnabled(); };
  const auto inactive = [&] { return !tree->isEnabled() && !all->isEnabled() && !none->isEnabled(); };
  const auto staleLabel = [&] { return !review || review->text().contains("Preview not current"); };
  const auto liveLabel = [&] { return !review || review->text().contains("Current preview"); };
  const auto lastScope = [&] { return edits.isEmpty() ? QJsonObject{} : edits.last().at(0).toJsonObject(); };
  const auto currentRow = [&](int row) { tree->setCurrentItem(tree->topLevelItem(row)); };
  const auto pressRow = [&](int row) {
    currentRow(row);
    tree->setFocus();
    QTest::keyClick(tree, Qt::Key_Space);
    QApplication::processEvents();
  };

  panel.setScope(initial);
  panel.setPreviewResult(QJsonObject{{"status","ok"}, {"cut_targets", report(true)}});
  check(interactive() && liveLabel() && tree->topLevelItemCount() == 2, "accepted real panel-shaped report enables controls");
  auto* previousC = tree->topLevelItem(1);
  check(previousC && previousC->checkState(0) == Qt::Unchecked && previousC->flags().testFlag(Qt::ItemIsEnabled),
        "moving C unchecked but eligible for explicit activation");
  panel.setScope(initial);
  check(interactive() && liveLabel() && tree->topLevelItem(1) == previousC, "identical scope refresh preserves authority");
  currentRow(0);
  check(!highlight.isEmpty() && !places.isEmpty(), "current row highlight and diagnostic places populated");
  edits.clear();

  // This deliberately precedes setPreviewResult(empty), reproducing the
  // presenter boundary that previously left the stale report interactive.
  panel.setScope(changed);
  check(inactive() && staleLabel(), "same-mode membership change immediately disables stale controls");
  check(tree->topLevelItem(1) == previousC, "stale tree retained across synchronous callbacks");
  check(highlight.isEmpty() && places.isEmpty(), "scope invalidation clears old highlight and diagnostic places");
  pressRow(1);
  QTest::mouseClick(all, Qt::LeftButton);
  QTest::mouseClick(none, Qt::LeftButton);
  check(edits.isEmpty(), "real input cannot activate stale moving row or buttons");
  // Defend direct itemChanged too, not only the disabled widgets. The old
  // code would use A checked in the previous report, re-including A with C.
  previousC->setCheckState(0, Qt::Unchecked);
  edits.clear();
  previousC->setCheckState(0, Qt::Checked);
  const auto attempted = lastScope().value("targets").toObject().value("included").toArray();
  if (!edits.isEmpty()) std::cerr << "Stale included list: " << QJsonDocument(attempted).toJson(QJsonDocument::Compact).constData() << '\n';
  check(edits.isEmpty(), "programmatic old row cannot reinclude A with C");
  edits.clear();
  QMetaObject::invokeMethod(all, "clicked", Qt::DirectConnection, Q_ARG(bool, false));
  QMetaObject::invokeMethod(none, "clicked", Qt::DirectConnection, Q_ARG(bool, false));
  check(edits.isEmpty(), "direct old button signals remain guarded");
  currentRow(0);
  check(highlight.isEmpty() && places.isEmpty(), "old selection cannot restore highlight");
  panel.setScope(initial);
  check(inactive() && staleLabel(), "return to old scope cannot revive stale report");
  panel.setComputing(true);
  panel.setComputing(false);
  check(inactive(), "cancelled computing cannot revive stale report");

  panel.setScope(changed);
  panel.setPreviewResult(QJsonObject{{"status","ok"}, {"cut_targets", report(false)}});
  check(interactive() && liveLabel() && tree->topLevelItem(0)->checkState(0) == Qt::Unchecked,
        "accepted updated preview re-enables with A unchecked");
  edits.clear();
  pressRow(1);
  const QJsonObject onlyC = lastScope();
  check(edits.size() == 1 && onlyC == scope("explicit", QJsonArray{id("C","OC")}),
        "fresh moving-row click emits only C and excludes old A");
  panel.setScope(onlyC);
  check(inactive() && staleLabel(), "mode change invalidates fresh automatic preview");
  panel.setScope(explicitEmpty);
  panel.setPreviewResult(QJsonObject{{"status","ok"}, {"cut_targets", report(false, "explicit")}});
  check(interactive() && liveLabel(), "accepted explicit preview restores controls");
  edits.clear();
  QTest::mouseClick(all, Qt::LeftButton);
  check(edits.size() == 1 && lastScope() == initial, "fresh select all preserves automatic semantics");
  edits.clear();
  QTest::mouseClick(none, Qt::LeftButton);
  check(edits.size() == 1 && lastScope() == explicitEmpty, "fresh select none preserves explicit empty semantics");

  // Existing body exceptions must survive conversion to explicit mode.
  QJsonObject a2 = id("A","OA"); a2.insert("body","A2");
  const auto exceptionScope = scope("automatic", {}, QJsonArray{a2});
  panel.setScope(exceptionScope);
  panel.setPreview(report(true));
  edits.clear();
  auto* moving = tree->topLevelItem(1);
  moving->setExpanded(true);
  tree->setCurrentItem(moving->child(0));
  tree->setFocus();
  QTest::keyClick(tree, Qt::Key_Space);
  QJsonObject c2 = id("C","OC"); c2.insert("body","C2");
  check(edits.size() == 1 && lastScope() == scope("explicit", QJsonArray{id("A","OA"),id("C","OC")},
                                                 QJsonArray{a2,c2}), "fresh moving body preserves old and sibling exceptions");
  panel.setPreviewResult({});
  check(inactive() && staleLabel(), "ordinary empty preview still marks stale");
  std::cout << passed << " passed, " << failed << " failed" << std::endl;
  return failed ? 1 : 0;
}
