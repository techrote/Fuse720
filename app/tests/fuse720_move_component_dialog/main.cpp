// SPDX-License-Identifier: MIT
// Offscreen Qt witness of the production MoveToComponentDialog.
// Model acceptance is supplied by deterministic HybridModel fixture callbacks;
// no real B-rep mutation or model integration is claimed.
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QtTest/QTest>

#include <functional>
#include <iostream>
#include <vector>

#include "../../framework/HybridAssembly.hpp"
#include "../../framework/ModelMessages.hpp"
#include "../../framework/Dialogs.hpp"

namespace {
int checks = 0;
int failed = 0;
void check(bool ok, const char* label) {
  ++checks;
  if (!ok) {
    ++failed;
    std::cerr << "FAIL: " << label << '\n';
  }
}
std::function<void(QDialog&)> inspectDialog;
QJsonObject row(const QString& name, const QString& location, const QString& component, const QString& occurrence,
                const QString& parent, bool eligible, bool create) {
  return {{"name", name}, {"path", location}, {"component", component}, {"occurrence", occurrence},
          {"parent_occurrence", parent}, {"eligible", eligible}, {"can_create", create},
          {"reason", eligible ? QString() : QStringLiteral("Existing destination refused")},
          {"create_reason", create ? QString() : QStringLiteral("Cannot create here")}};
}
QJsonObject destination(const QString& component, const QString& occurrence) {
  return {{"component", component}, {"occurrence", occurrence}};
}
struct Fixture {
  QJsonArray rows{
      row("Assembly", "Assembly", "C0", "", "", true, true),
      row("Upper", "Assembly / Upper", "C1", "oc-upper", "", true, true),
      row("Cover", "Assembly / Upper / Cover", "C2", "oc-upper-cover", "oc-upper", true, true),
      row("Lower", "Assembly / Lower", "C3", "oc-lower", "", true, true),
      // Shared component definition, another occurrence. The path matters.
      row("Cover", "Assembly / Lower / Cover", "C2", "oc-lower-cover", "oc-lower", true, true),
      row("Locked", "Assembly / Locked", "C4", "oc-locked", "", false, true)};
  std::vector<QJsonObject> queries;
  std::vector<QJsonObject> commands;
  mitcad::HybridModel model() {
    return {
        [this](const QJsonObject& q) {
          queries.push_back(q);
          if (q.value("query") == QStringLiteral("transfer_bodies")) {
            // Body Transfer is a different plan from dependency-moving or
            // creation. No inference from the earlier rows' eligibility.
            QJsonArray transfers;
            for (const auto& val : rows) {
              QJsonObject r = val.toObject();
              const bool ok = r.value("occurrence") == QStringLiteral("oc-upper-cover");
              r.insert("eligible", ok);
              r.insert("reason", ok ? QString() : QStringLiteral("Transfer refused"));
              transfers.append(r);
            }
            return QJsonObject{{"name", "Source"}, {"destinations", transfers},
                               {"bodies", QJsonArray{QJsonObject{{"name", "Case body"}}}}};
          }
          return QJsonObject{{"destinations", rows}, {"problems", QJsonArray{}}, {"groups", QJsonArray{}},
                             {"conflicts", QJsonArray{}}};
        },
        [this](const QJsonObject& cmd, QJsonObject* result) {
          commands.push_back(cmd);
          if (result != nullptr) {
            *result = {{"components", QJsonArray{QJsonObject{{"component", "C2"}, {"name", "Cover"}}}},
                       {"component", "C2"}, {"component_name", "Cover"}, {"name", "Test transfer"}};
          }
          return true;
        }};
  }
};
QTreeWidgetItem* occurrence(QTreeWidget& tree, const QString& id) {
  for (QTreeWidgetItemIterator i(&tree); *i; ++i) {
    if ((*i)->data(0, Qt::UserRole).toJsonObject().value("occurrence").toString() == id)
      return *i;
  }
  return nullptr;
}
void choose(QTreeWidget& tree, QTreeWidgetItem* item) {
  if (!item) {
    check(false, "destination row exists");
    return;
  }
  tree.scrollToItem(item);
  QApplication::processEvents();
  const QRect rect = tree.visualItemRect(item);
  QTest::mouseClick(tree.viewport(), Qt::LeftButton, Qt::NoModifier, rect.center());
  check(tree.currentItem() == item, "real Qt click selects exact model row");
}
struct Controls {
  QTreeWidget* tree;
  QLineEdit* search;
  QLabel* matches;
  QPushButton* move;
  explicit Controls(QDialog& d)
      : tree(d.findChild<QTreeWidget*>("moveDestinations")),
        search(d.findChild<QLineEdit*>("moveComponentTargetSearch")),
        matches(d.findChild<QLabel*>("moveComponentTargetMatches")),
        move(d.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)) {}
  bool ready() const { return tree && search && matches && move; }
};
} // namespace

// Only the generic dialog dispatch and message translation are substituted;
// the production dialog and shared target-search widget are compiled/linked.
namespace mitcad {
void prepareModal(QDialog*) {}
int execDialog(QDialog* dialog) {
  QTimer::singleShot(0, dialog, [dialog] {
    inspectDialog(*dialog);
    if (dialog->isVisible())
      dialog->reject(); // avoid a hung test when a check fails
  });
  return dialog->exec();
}
QString modelMessage(const QString& english) { return english; }
QString modelMessage(const char* english) { return QString::fromUtf8(english); }
} // namespace mitcad

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  if (argc != 2)
    return 2;
  const bool profileB = QByteArray(argv[1]) == "B";
  qputenv("FUSE720_UI_PROFILE", profileB ? QByteArray("B") : QByteArray("A"));
  const QJsonObject features{{"features", QJsonArray{"F1"}}};
  const QJsonObject bodies{{"bodies", QJsonArray{"B1"}}, {"source_occurrence", "oc-source"}};

  if (!profileB) {
    Fixture fixture;
    inspectDialog = [&](QDialog& dialog) {
      Controls c(dialog);
      check(c.tree && c.move, "A keeps existing controls");
      check(!c.search && !c.matches, "A has no added search or count");
      if (c.tree && c.move) {
        check(c.tree->currentItem() == occurrence(*c.tree, "oc-lower-cover"), "A retains Browser drop destination");
        check(c.move->isEnabled(), "A valid existing destination remains ready");
        choose(*c.tree, occurrence(*c.tree, "oc-upper-cover"));
        check(c.move->isEnabled(), "A ordinary selection still ready");
      }
      dialog.reject();
    };
    const bool acceptedA = mitcad::moveToComponent(nullptr, fixture.model(), features, destination("C2", "oc-lower-cover"));
    check(!acceptedA && fixture.commands.empty(), "A cancel does not dispatch");
  } else {
    Fixture f;
    inspectDialog = [&](QDialog& dialog) {
      Controls c(dialog);
      check(c.ready(), "B exposes actual search UI");
      if (!c.ready()) return;
      auto* lower = occurrence(*c.tree, "oc-lower-cover");
      auto* upper = occurrence(*c.tree, "oc-upper-cover");
      auto* parent = occurrence(*c.tree, "oc-upper");
      auto* root = occurrence(*c.tree, "");
      check(lower && upper && parent && root, "fixture includes duplicate names and tree ancestors");
      if (!lower || !upper || !parent || !root) return;
      const QJsonObject original = lower->data(0, Qt::UserRole).toJsonObject();
      check(c.tree->currentItem() == lower && c.move->isEnabled(), "B preserves explicitly supplied Browser drop");
      check(c.matches->text().startsWith("6 matching"), "initial total counts real rows");
      const auto before = f.queries.size();
      c.search->setFocus();
      c.search->setText("  COVER ");
      check(c.matches->text().startsWith("2 matching"), "name match includes both distinct occurrence rows");
      check(c.tree->currentItem() == lower && c.move->isEnabled(), "matching explicit destination retained");
      check(f.queries.size() == before, "search with same selected identity does not requery");
      QTest::keyClick(c.search, Qt::Key_Return);
      check(f.commands.empty() && dialog.isVisible(), "Enter in search never activates ready Move");
      c.search->setText("Upper / Cover");
      check(lower->isHidden() && !upper->isHidden() && !parent->isHidden() && !root->isHidden(),
            "path filter shows only matching branch and its ancestors");
      check(c.tree->currentItem() == nullptr && !c.move->isEnabled(),
            "hidden old choice clears and invalidates model plan");
      check(lower->data(0, Qt::UserRole).toJsonObject() == original, "filter preserves stored row identity");
      QTest::keyClick(c.search, Qt::Key_Return);
      check(f.commands.empty() && dialog.isVisible(), "Enter with no selected destination never moves");
      c.search->setText("not a component");
      check(c.matches->text().startsWith("No matching") && !c.move->isEnabled(), "zero-match negative");
      c.search->clear();
      check(!lower->isHidden() && !upper->isHidden() && !c.tree->currentItem() && !c.move->isEnabled(),
            "clear restores rows but never restores a cleared choice");
      c.search->setText("upper / cover");
      choose(*c.tree, upper);
      check(c.move->isEnabled(), "valid explicit path selection enables original move");
      check(f.commands.empty(), "query and selection alone never write");
      QTest::mouseClick(c.move, Qt::LeftButton);
    };
    check(mitcad::moveToComponent(nullptr, f.model(), features, destination("C2", "oc-lower-cover")),
          "real dialog ordinary acceptance succeeds");
    check(f.commands.size() == 1, "exactly one move command");
    if (f.commands.size() == 1) {
      const auto cmd = f.commands.front();
      check(cmd.value("cmd") == QStringLiteral("move_to_component"), "existing shared command route");
      check(cmd.value("features") == features.value("features"), "feature selection unchanged");
      const auto dest = cmd.value("destination").toObject();
      check(dest.value("kind") == QStringLiteral("existing") && dest.value("component") == QStringLiteral("C2") &&
                dest.value("occurrence") == QStringLiteral("oc-upper-cover"),
            "identical names retain exact selected occurrence IDs");
    }

    Fixture create;
    inspectDialog = [&](QDialog& dialog) {
      Controls c(dialog);
      check(c.ready(), "B search exists in creation workflow");
      if (!c.ready()) return;
      c.search->setText("locked");
      choose(*c.tree, occurrence(*c.tree, "oc-locked"));
      check(!c.move->isEnabled(), "existing-target eligibility refuses locked row");
      auto* createButton = dialog.findChild<QRadioButton*>("moveCreateNew");
      auto* name = dialog.findChild<QLineEdit*>("moveNewName");
      if (!(createButton && name)) { check(false, "create controls exist"); return; }
      // A Qt radio button's hit region is its indicator and label, not
      // the centre of a full-width layout row.
      QTest::mouseClick(createButton, Qt::LeftButton, Qt::NoModifier,
                        QPoint(8, createButton->height() / 2));
      check(createButton->isChecked(), "real radio click enables Create New");
      name->setText("New Lid");
      check(c.move->isEnabled(), "create-parent uses existing independent can_create flag");
      c.search->setText("upper / cover");
      check(!c.tree->currentItem() && !c.move->isEnabled(), "creation plan clears hidden parent");
      choose(*c.tree, occurrence(*c.tree, "oc-upper-cover"));
      check(c.move->isEnabled(), "explicit new parent ready");
      QTest::mouseClick(c.move, Qt::LeftButton);
    };
    check(mitcad::moveToComponent(nullptr, create.model(), features, {}), "actual new-component dialog accepts");
    check(create.commands.size() == 1, "create dispatches one existing command");
    if (create.commands.size() == 1) {
      const auto d = create.commands.front().value("destination").toObject();
      check(d.value("kind") == QStringLiteral("new") && d.value("parent") == QStringLiteral("C2") &&
                d.value("parent_occurrence") == QStringLiteral("oc-upper-cover") &&
                d.value("name") == QStringLiteral("New Lid"),
            "create-parent IDs and name remain engine's original payload");
    }

    Fixture transfer;
    inspectDialog = [&](QDialog& dialog) {
      Controls c(dialog);
      check(c.ready(), "B search exists in body-transfer workflow");
      if (!c.ready()) return;
      auto* mode = dialog.findChild<QCheckBox*>("moveBodiesOnly");
      if (!mode) { check(false, "transfer checkbox exists"); return; }
      c.search->setText("lower / cover");
      choose(*c.tree, occurrence(*c.tree, "oc-lower-cover"));
      check(c.move->isEnabled(), "ordinary move eligible before transfer mode");
      QTest::mouseClick(mode, Qt::LeftButton);
      check(!c.move->isEnabled(), "separate transfer plan refuses same row");
      c.search->setText("upper / cover");
      check(!c.tree->currentItem() && !c.move->isEnabled(), "transfer hidden old choice invalidated");
      choose(*c.tree, occurrence(*c.tree, "oc-upper-cover"));
      check(c.move->isEnabled(), "eligible transfer plan ready");
      check(transfer.commands.empty(), "no search/checkbox action dispatches command");
      QTest::mouseClick(c.move, Qt::LeftButton);
    };
    check(mitcad::moveToComponent(nullptr, transfer.model(), bodies, {}), "actual Body Transfer dialog accepts");
    check(transfer.commands.size() == 1, "transfer dispatches one command");
    if (transfer.commands.size() == 1) {
      const auto cmd = transfer.commands.front();
      check(cmd.value("cmd") == QStringLiteral("transfer_bodies"), "original Body Transfer route");
      check(cmd.value("bodies") == bodies.value("bodies") &&
                cmd.value("source_occurrence") == bodies.value("source_occurrence"), "original source body IDs");
      check(cmd.value("destination").toObject() == destination("C2", "oc-upper-cover"),
            "transfer uses exact explicitly selected occurrence");
    }
  }
  std::cout << (checks - failed) << "/" << checks << " actual Qt dialog checks passed, profile " << argv[1] << '\n';
  return failed == 0 ? 0 : 1;
}