// SPDX-License-Identifier: MIT
// The timeline's History list (mitcad#2427): the bodies a History row's light
// bulb shows and hides: each body under the feature that made it (`F2` of
// `F2.b0`) and under the last feature that changed it when that is
// another one. A click on a row holds the list's place until the time for a
// double-click has passed (mitcad#7652), so that the rows the selection adds
// to the Browser do not put another row under the second press.
#include "UnitTests.hpp"
#include "browser/DocumentSnapshot.hpp"
#include "browser/TimelineWidget.hpp"
#include "framework/Command.hpp"
#include "framework/Selection.hpp"

#include <cstdio>
#include <functional>
#include <memory>

#include <QAction>
#include <QApplication>
#include <QByteArray>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QEventLoop>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QPointingDevice>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QWidget>

#include <TopoDS_Shape.hxx>

namespace {

int failures = 0;

void check(bool condition, const char* expression, int line) {
  if (!condition) {
    std::fprintf(stderr, "timeline_presentation.cpp:%d: check failed: %s\n", line, expression);
    ++failures;
  }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

using namespace mitcad;

DocumentSnapshot::Body body(const QString& uid, const QString& lastFeature) {
  DocumentSnapshot::Body made;
  made.uid = uid;
  made.name = uid;
  made.component = QStringLiteral("C0");
  made.lastFeature = lastFeature;
  return made;
}

void bodiesTests() {
  DocumentSnapshot snapshot;
  // F1 made F1.b0, which the fillet F3 changed last; F2 made two bodies,
  // the second changed last by itself; F4 made F4.b0 and nothing changed
  // it since (no last feature told).
  for (const DocumentSnapshot::Body& made :
       {body(QStringLiteral("F1.b0"), QStringLiteral("F3")), body(QStringLiteral("F2.b1"), QStringLiteral("F2")),
        body(QStringLiteral("F2.b0"), QString()), body(QStringLiteral("F4.b0"), QString())}) {
    snapshot.bodies.insert(made.uid, made);
  }
  const QHash<QString, QStringList> bodies = snapshot.bodiesByFeature();
  CHECK(bodies.value(QStringLiteral("F1")) == QStringList{QStringLiteral("F1.b0")});
  CHECK(bodies.value(QStringLiteral("F3")) == QStringList{QStringLiteral("F1.b0")});
  // In the bodies' uid order, each once.
  CHECK((bodies.value(QStringLiteral("F2")) == QStringList{QStringLiteral("F2.b0"), QStringLiteral("F2.b1")}));
  CHECK(bodies.value(QStringLiteral("F4")) == QStringList{QStringLiteral("F4.b0")});
  CHECK(!bodies.contains(QStringLiteral("F5")));
  CHECK(bodies.size() == 4);
  // No bodies: none for any feature.
  CHECK(DocumentSnapshot().bodiesByFeature().isEmpty());
}

// A model that answers every query with nothing.
class NoModel : public CommandContext {
public:
  QJsonValue query(const QJsonObject&) const override { return QJsonObject(); }
  std::shared_ptr<geometry::Shape> bodyShape(const QString&) const override { return nullptr; }
  TopoDS_Shape itemShape(const SelectionItem&) const override { return TopoDS_Shape(); }
  TopoDS_Shape analysisShape(const QJsonObject&) const override { return TopoDS_Shape(); }
};

void clickHoldsListTests() {
  DocumentSnapshot snapshot;
  DocumentSnapshot::Component root;
  root.uid = QStringLiteral("C0");
  root.name = QStringLiteral("Root");
  snapshot.components.append(root);
  snapshot.activeComponent = root.uid;
  for (int i = 0; i < 3; ++i) {
    DocumentSnapshot::Feature made;
    made.uid = QStringLiteral("F%1").arg(i + 1);
    made.name = QStringLiteral("Loft%1").arg(i + 1);
    made.type = QStringLiteral("loft");
    made.status = QStringLiteral("ok");
    made.component = root.uid;
    made.index = i;
    snapshot.features.append(made);
  }
  snapshot.marker = static_cast<int>(snapshot.features.size());

  const NoModel model;
  TimelineWidget timeline(model);
  timeline.resize(260, 300);
  timeline.setPresentation(TimelineWidget::Presentation::List);
  timeline.rebuild(snapshot);
  timeline.show();
  QCoreApplication::processEvents();
  auto* list = timeline.findChild<QTreeWidget*>(QStringLiteral("timelineHistoryList"));
  CHECK(list != nullptr && list->topLevelItemCount() == 3);
  if (list == nullptr || list->topLevelItemCount() != 3) {
    return;
  }
  bool held = false;
  bool heldAtSelection = false;
  QStringList clicked;
  QObject::connect(&timeline, &TimelineWidget::listMarkerHeld, &timeline, [&held](bool now) { held = now; });
  QObject::connect(&timeline, &TimelineWidget::featuresClicked, &timeline, [&] {
    heldAtSelection = held;
    clicked = timeline.selectedFeatures();
  });
  QWidget* rows = list->viewport();
  const QPoint at = list->visualItemRect(list->topLevelItem(1)).center();
  for (const QEvent::Type type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
    QMouseEvent event(type, QPointF(at), QPointF(rows->mapTo(rows->window(), at)), QPointF(rows->mapToGlobal(at)),
                      Qt::LeftButton, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,
                      Qt::NoModifier, QPointingDevice::primaryPointingDevice());
    QCoreApplication::sendEvent(rows, &event);
  }
  // Held before the window follows the selection, and still for the second
  // press; let go once none can come.
  CHECK(clicked == QStringList{QStringLiteral("F2")});
  CHECK(heldAtSelection);
  CHECK(held);
  QElapsedTimer since;
  since.start();
  while (held && since.elapsed() < 10000) {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
  }
  CHECK(!held);
}

// Profile B advertises the current scope even when it hides no features.
// Its menu offers a real Timeline search, not a new model command. Compare
// the same snapshot in both presentations using the production constructor
// policy and the existing search/selection machinery.
void profileReviewTests() {
  DocumentSnapshot snapshot;
  for (const QString& uid : {QStringLiteral("C0"), QStringLiteral("C1"), QStringLiteral("C2")}) {
    DocumentSnapshot::Component component;
    component.uid = uid;
    component.name = uid;
    snapshot.components.append(component);
  }
  snapshot.activeComponent = QStringLiteral("C1");
  const auto append = [&](const QString& uid, const QString& component, const QString& status, bool acknowledged) {
    DocumentSnapshot::Feature feature;
    feature.uid = uid;
    feature.name = uid;
    feature.type = QStringLiteral("loft");
    feature.component = component;
    feature.status = status;
    feature.acknowledged = acknowledged;
    feature.index = static_cast<int>(snapshot.features.size());
    snapshot.features.append(feature);
  };
  append(QStringLiteral("F1"), QStringLiteral("C1"), QStringLiteral("error"), false);
  append(QStringLiteral("F2"), QStringLiteral("C1"), QStringLiteral("warning"), false);
  append(QStringLiteral("F3"), QStringLiteral("C1"), QStringLiteral("warning"), true);
  append(QStringLiteral("F4"), QStringLiteral("C2"), QStringLiteral("error"), false);
  append(QStringLiteral("F5"), QStringLiteral("C2"), QStringLiteral("pending"), false);
  append(QStringLiteral("F6"), QStringLiteral("C0"), QStringLiteral("ok"), false);
  // Intentionally independent status and marker metadata: F4 is a hidden
  // dependent after the shown marker; the readout must not infer placement
  // from the warning/error strings. Restore the original marker for search.
  snapshot.marker = 3;
  snapshot.timelineKey = QByteArray("same-source-key");

  QSettings settings;
  settings.setValue(QStringLiteral("timeline/filter"), QStringLiteral("active"));
  settings.setValue(QStringLiteral("timeline/subcomponents"), false);
  settings.sync();
  class DependencyModel : public NoModel {
  public:
    mutable QStringList reads;
    bool malformed = false;
    bool empty = false;
    QJsonValue query(const QJsonObject& request) const override {
      if (request.value(QStringLiteral("query")).toString() != QStringLiteral("dependents")) {
        return NoModel::query(request);
      }
      const QString uid = request.value(QStringLiteral("uid")).toString();
      reads << uid;
      if (empty) {
        return QJsonObject{{QStringLiteral("dependents"), QJsonArray()}};
      }
      const auto row = [](const QString& id, const QString& name) {
        return QJsonObject{{QStringLiteral("uid"), id}, {QStringLiteral("name"), name}};
      };
      QJsonArray rows{row(QStringLiteral("F4"), QStringLiteral("Hidden dependent")),
                      row(QStringLiteral("F3"), QStringLiteral("Acknowledged dependent"))};
      if (malformed) {
        rows.append(row(QStringLiteral("F4"), QStringLiteral("Duplicate")));
      }
      return QJsonObject{{QStringLiteral("dependents"), rows},
                         {QStringLiteral("cam"), QJsonArray{QJsonObject{{QStringLiteral("cam_setup"), 1},
                                                                        {QStringLiteral("name"), QStringLiteral("CAM")}}}}};
    }
  };
  DependencyModel model;

  struct ReviewMenu {
    bool scope = false;
    bool all = false;
    bool scopeEnabled = false;
    bool allEnabled = false;
    bool inspect = false;
    bool inspectEnabled = false;
  };
  // The actual popup is inspected and its real QAction triggered. The
  // timer runs in the menu's own event loop, as in the menu lifetime tests.
  const auto inspectMenu = [](TimelineWidget& timeline, const QString& choose = QString(),
                              const std::function<void()>& beforeTrigger = {}) {
    ReviewMenu result;
    QTimer::singleShot(0, &timeline, [&] {
      auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
      CHECK(menu != nullptr);
      if (menu == nullptr) {
        menu = timeline.findChild<QMenu*>(QString(), Qt::FindDirectChildrenOnly);
      }
      if (menu == nullptr) {
        return;
      }
      QAction* selected = nullptr;
      for (QAction* action : menu->actions()) {
        if (action->objectName() == QStringLiteral("fuse720ReviewScope")) {
          result.scope = true;
          result.scopeEnabled = action->isEnabled();
        } else if (action->objectName() == QStringLiteral("fuse720ReviewAll")) {
          result.all = true;
          result.allEnabled = action->isEnabled();
        } else if (action->objectName() == QStringLiteral("fuse720InspectDependents")) {
          result.inspect = true;
          result.inspectEnabled = action->isEnabled();
        }
        if (!choose.isEmpty() && action->objectName() == choose && action->isEnabled()) {
          selected = action;
        }
      }
      if (selected != nullptr) {
        if (beforeTrigger) {
          beforeTrigger();
        }
        selected->trigger();
      }
      menu->close();
    });
    timeline.showFilterMenu(timeline.mapToGlobal(QPoint(2, 2)));
    return result;
  };

  TimelineWidget original(model, nullptr, fuse720::WorkspaceProfile::A);
  original.rebuild(snapshot);
  original.resize(640, 80);
  original.show();
  QCoreApplication::processEvents();
  auto* a = original.findChild<QToolButton*>(QStringLiteral("timelineFilterButton"));
  CHECK(a != nullptr && a->text().isEmpty());
  const auto oldMenu = inspectMenu(original);
  CHECK(!oldMenu.scope && !oldMenu.all && !oldMenu.inspect);
  original.hide();

  TimelineWidget review(model, nullptr, fuse720::WorkspaceProfile::B);
  review.rebuild(snapshot);
  review.resize(800, 90);
  review.show();
  QCoreApplication::processEvents();
  auto* b = review.findChild<QToolButton*>(QStringLiteral("timelineFilterButton"));
  CHECK(b != nullptr && b->text() == QStringLiteral("Active 3/6"));
  CHECK(b != nullptr && b->isChecked());
  int markerRequests = 0;
  QObject::connect(&review, &TimelineWidget::markerRequested, &review, [&] { ++markerRequests; });
  // B uses the exact canonical model query, including a dependent hidden
  // by active-component scope; no filter, marker, selection or preview edit.
  CHECK(!inspectMenu(review).inspectEnabled);
  review.selectFeature(QStringLiteral("F1"));
  int hoverRequests = 0;
  QObject::connect(&review, &TimelineWidget::featuresHovered, &review, [&] { ++hoverRequests; });
  const auto dependency = inspectMenu(review, QStringLiteral("fuse720InspectDependents"));
  CHECK(dependency.inspect && dependency.inspectEnabled);
  QCoreApplication::processEvents();
  auto* readout = review.findChild<QMessageBox*>(QStringLiteral("fuse720DependencyReadout"));
  CHECK(readout != nullptr);
  if (readout != nullptr) {
    CHECK(readout->text().contains(QStringLiteral("2 dependent feature IDs")));
    CHECK(readout->text().contains(QStringLiteral("1 other model-reported CAM users")));
    CHECK(readout->text().contains(QStringLiteral("not a geometry preview")));
    CHECK(readout->text().contains(QStringLiteral("Last shown marker: 3 / 6 features")));
    CHECK(readout->text().contains(QStringLiteral("before shown marker")));
    CHECK(readout->detailedText().contains(QStringLiteral("F4")));
    CHECK(readout->detailedText().contains(QStringLiteral("F3")));
    CHECK(readout->detailedText().contains(QStringLiteral("warning (acknowledged)")));
    CHECK(readout->detailedText().contains(QStringLiteral("at or after shown marker")));
    readout->close();
  }
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  CHECK(model.reads == QStringList{QStringLiteral("F1")});
  CHECK(review.filter() == TimelineWidget::kActiveFilter);
  CHECK(review.selectedFeature() == QStringLiteral("F1"));
  CHECK(markerRequests == 0 && hoverRequests == 0 && review.markerPosition() == snapshot.marker);

  // Same UID and key still do not identify the same rendered snapshot.
  inspectMenu(review, QStringLiteral("fuse720InspectDependents"), [&] {
    CHECK(!review.refresh(snapshot)); // lightweight refresh, unchanged key
    review.selectFeature(QStringLiteral("F1"));
  });
  QCoreApplication::processEvents();
  CHECK(review.findChild<QMessageBox*>(QStringLiteral("fuse720DependencyReadout")) == nullptr);
  CHECK(model.reads.size() == 1);
  inspectMenu(review, QStringLiteral("fuse720InspectDependents"), [&] {
    review.rebuild(snapshot);
    review.selectFeature(QStringLiteral("F1"));
  });
  QCoreApplication::processEvents();
  CHECK(review.findChild<QMessageBox*>(QStringLiteral("fuse720DependencyReadout")) == nullptr);
  CHECK(model.reads.size() == 1);

  model.malformed = true;
  inspectMenu(review, QStringLiteral("fuse720InspectDependents"));
  QCoreApplication::processEvents();
  readout = review.findChild<QMessageBox*>(QStringLiteral("fuse720DependencyReadout"));
  CHECK(readout != nullptr);
  if (readout != nullptr) {
    CHECK(readout->text().contains(QStringLiteral("unavailable")));
    CHECK(!readout->text().contains(QStringLiteral("0 dependent")));
    CHECK(readout->detailedText().isEmpty());
    readout->close();
  }
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  CHECK(model.reads.size() == 2);
  model.malformed = false;
  model.empty = true;
  inspectMenu(review, QStringLiteral("fuse720InspectDependents"));
  QCoreApplication::processEvents();
  readout = review.findChild<QMessageBox*>(QStringLiteral("fuse720DependencyReadout"));
  CHECK(readout != nullptr);
  if (readout != nullptr) {
    CHECK(readout->text().contains(QStringLiteral("0 dependent feature IDs")));
    CHECK(readout->text().contains(QStringLiteral("0 other model-reported CAM users")));
    CHECK(readout->detailedText().isEmpty());
    readout->close();
  }
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  CHECK(model.reads.size() == 3);
  review.setSelectedFeatures({QStringLiteral("F1"), QStringLiteral("F2")});
  CHECK(!inspectMenu(review).inspectEnabled);
  CHECK(model.reads.size() == 3);
  review.setSelectedFeatures({});
  snapshot.marker = static_cast<int>(snapshot.features.size());
  review.rebuild(snapshot);

  const auto current = inspectMenu(review, QStringLiteral("fuse720ReviewScope"));
  CHECK(current.scope && current.all && current.scopeEnabled && current.allEnabled);
  CHECK(review.searchMatches() == (QStringList{QStringLiteral("F1"), QStringLiteral("F2")}));
  CHECK(review.filter() == TimelineWidget::kActiveFilter);
  CHECK(review.markerPosition() == snapshot.marker);
  // Search is still the regular search. An all-components inspection reveals
  // the other failure, but neither persists the temporary scope nor rolls
  // the timeline marker.
  const auto all = inspectMenu(review, QStringLiteral("fuse720ReviewAll"));
  CHECK(all.allEnabled);
  CHECK(review.searchMatches() == (QStringList{QStringLiteral("F1"), QStringLiteral("F2"), QStringLiteral("F4")}));
  CHECK(review.filter().isEmpty());
  CHECK(b != nullptr && b->text() == QStringLiteral("All 6") && !b->isChecked());
  CHECK(QSettings().value(QStringLiteral("timeline/filter")).toString() == QStringLiteral("active"));
  CHECK(!QSettings().value(QStringLiteral("timeline/subcomponents")).toBool());
  CHECK(markerRequests == 0 && review.markerPosition() == snapshot.marker);
  review.stepSearch(-1);
  CHECK(review.selectedFeature() == QStringLiteral("F4"));
  CHECK(markerRequests == 0 && review.markerPosition() == snapshot.marker);

  review.closeSearch();
  review.setPresentation(TimelineWidget::Presentation::List);
  CHECK(b != nullptr && b->text() == QStringLiteral("All 6"));
  const auto noHidden = inspectMenu(review);
  CHECK(noHidden.scopeEnabled && !noHidden.allEnabled);
  review.setReadOnly(true);
  const auto readonly = inspectMenu(review);
  CHECK(!readonly.scopeEnabled && !readonly.allEnabled && !readonly.inspectEnabled);
  review.setReadOnly(false);
  for (auto& feature : snapshot.features) {
    feature.status = QStringLiteral("ok");
  }
  review.rebuild(snapshot);
  const auto clean = inspectMenu(review);
  CHECK(!clean.scopeEnabled && !clean.allEnabled);
  CHECK(!review.isSearchOpen() && markerRequests == 0);
}

} // namespace

int timelinePresentationTests() {
  const QSettings::Format format = QSettings::defaultFormat();
  const QString organization = QCoreApplication::organizationName();
  const QString application = QCoreApplication::applicationName();
  QCoreApplication::setOrganizationName(QStringLiteral("MitcadTest"));
  QCoreApplication::setApplicationName(QStringLiteral("timeline_presentation"));
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QTemporaryDir directory;
  CHECK(directory.isValid());
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, directory.path());

  bodiesTests();
  clickHoldsListTests();
  profileReviewTests();

  QSettings::setDefaultFormat(format);
  QCoreApplication::setOrganizationName(organization);
  QCoreApplication::setApplicationName(application);
  return failures;
}

MITCAD_UNIT_TEST(timelinePresentationTests);
