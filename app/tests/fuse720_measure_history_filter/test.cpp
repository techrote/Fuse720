// SPDX-License-Identifier: MIT
#include "../../commands/Fuse720MeasureHistoryFilter.hpp"
#include <QApplication>
#include <QListWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtTest/QTest>
#include <array>
#include <iostream>

using namespace mitcad::fuse720;

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  int passed = 0, failed = 0;
  auto check = [&](bool ok, const char* description) {
    if (ok) ++passed;
    else { ++failed; std::cerr << "FAIL: " << description << '\n'; }
  };
  QWidget a;
  check(makeMeasureHistoryFilter(WorkspaceProfile::A, &a) == nullptr, "A has no filter");
  check(a.findChildren<QLineEdit*>().isEmpty(), "A has no added widget");
  QWidget b;
  auto* layout = new QVBoxLayout(&b);
  auto* filter = makeMeasureHistoryFilter(WorkspaceProfile::B, &b);
  check(filter != nullptr, "B creates actual filter");
  check(filter->objectName() == QStringLiteral("fuse720MeasureHistoryFilter"), "stable control id");
  check(!filter->accessibleName().isEmpty(), "accessible field is named");
  check(filter->isClearButtonEnabled(), "clear affordance");
  layout->addWidget(filter);
  auto* list = new QListWidget(&b);
  layout->addWidget(list);
  struct Row { int id; QString summary; QString details; };
  const std::array<Row, 3> history{{
      {7, QStringLiteral("7.  25.4 mm   Face / Face"), QStringLiteral("Bracket Face 4\nDistance 25.4 mm\n1.000 in")},
      {6, QStringLiteral("6.  90 deg   Edge"), QStringLiteral("Flange Edge 4\nAngle 90 deg")},
      {5, QStringLiteral("5.  10 mm    Vertex"), QStringLiteral("Point\nGeometry gone")}}};
  const auto refresh = [&] {
    list->clear();
    for (const auto& row : history) {
      if (measureHistoryMatches(filter->text(), row.summary, row.details)) {
        auto* item = new QListWidgetItem(row.summary, list);
        item->setData(Qt::UserRole, row.id);
      }
    }
  };
  QObject::connect(filter, &QLineEdit::textChanged, list, refresh);
  refresh();
  b.show();
  QCoreApplication::processEvents();
  check(list->count() == 3, "initial all rows in original order");
  check(list->item(0)->data(Qt::UserRole).toInt() == 7, "stable newest identity");
  filter->setFocus();
  QTest::keyClicks(filter, "FACE 1.000");
  check(list->count() == 1, "case insensitive terms span summary and details");
  check(list->item(0)->data(Qt::UserRole).toInt() == 7, "filtered original row identity");
  filter->selectAll();
  QTest::keyClicks(filter, "Edge 90");
  check(list->count() == 1, "multi-term angle filter");
  check(list->item(0)->data(Qt::UserRole).toInt() == 6, "another stable identity");
  filter->selectAll();
  QTest::keyClicks(filter, "Geometry gone");
  check(list->count() == 1, "unavailable geometry remains searchable");
  check(list->item(0)->data(Qt::UserRole).toInt() == 5, "gone row identity");
  filter->selectAll();
  QTest::keyClicks(filter, "mm edge");
  check(list->count() == 0, "different rows cannot jointly match");
  check(history.size() == 3, "underlying history remains intact");
  filter->clear();
  check(list->count() == 3, "clear restores all");
  filter->setText(QStringLiteral("  \t "));
  check(list->count() == 3, "whitespace restores all");
  filter->setText(QStringLiteral("25.4"));
  check(list->count() == 1, "decimal literal");
  filter->setText(QStringLiteral("25x4"));
  check(list->count() == 0, "not regex wildcard");
  filter->setText(QStringLiteral("Face mm"));
  check(list->count() == 1, "units and picked types");
  filter->hide();
  check(!filter->isVisible(), "folding permits hide");
  filter->show();
  check(filter->text() == QStringLiteral("Face mm"), "fold/reopen retains query");
  filter->clear();
  check(list->count() == 3 && list->item(2)->data(Qt::UserRole).toInt() == 5, "full history/order restored");
  check(a.findChildren<QLineEdit*>().isEmpty(), "B interaction did not change A");
  std::cout << passed << " passed; " << failed << " failed\n";
  return failed != 0;
}