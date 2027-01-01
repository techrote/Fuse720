// SPDX-License-Identifier: MIT
#include "../../browser/Fuse720DependencyReport.hpp"
#include "../../browser/Fuse720TimelineReview.hpp"
#include <QApplication>
#include <cstdlib>
#include <iostream>
using namespace mitcad::fuse720;
int main(int argc, char** argv) {
  QApplication app(argc, argv);
  int checks = 0;
  const auto expect = [&](bool passed, const char* what) {
    ++checks;
    if (!passed) {
      std::cerr << "FAIL: " << what << '\n';
      std::exit(1);
    }
  };
  QWidget parent;
  const QString headline = "<b>F1</b>: last shown snapshot only; no model changes.";
  const QStringList rows = {"F8 - <b>Cover</b> (warning; before shown marker)",
                            "F3 - Loft (error; at or after shown marker)",
                            "F19 - Pad (not in last timeline snapshot)"};
  expect(!canInspectDependencies(false, false, 1, true), "A preserves original menu");
  expect(canInspectDependencies(true, false, 1, true), "B feature action");
  expect(!canInspectDependencies(true, true, 1, true), "read-only source gating");
  expect(!canInspectDependencies(true, false, 2, true), "multiple selection blocked");
  expect(!sameTimelineReadEpoch(1, 2), "stale lease blocked");
  auto* dialog = dependencyReport(&parent, "Feature dependents (read-only)", headline, rows);
  dialog->show();
  app.processEvents();
  auto* summary = dialog->findChild<QLabel*>("fuse720DependencySummary");
  auto* filter = dialog->findChild<QLineEdit*>("fuse720DependencySearch");
  auto* counter = dialog->findChild<QLabel*>("fuse720DependencyCount");
  auto* detail = dialog->findChild<QPlainTextEdit*>("fuse720DependencyRows");
  expect(summary && filter && counter && detail, "actual controls exist");
  expect(summary->textFormat() == Qt::PlainText && summary->text() == headline, "literal summary");
  expect(detail->isReadOnly(), "rows cannot edit");
  expect(detail->isVisible() && filter->isVisible(), "details visible immediately");
  expect(detail->toPlainText() == rows.join('\n'), "ordered literal rows");
  expect(counter->text().startsWith("3 of 3"), "initial all rows");
  filter->setText("  eRRoR ");
  expect(detail->toPlainText() == rows.at(1), "case-insensitive status filter");
  expect(counter->text().startsWith("1 of 3"), "filtered count");
  filter->setText("F19");
  expect(detail->toPlainText() == rows.at(2), "UID match retains unavailable state");
  filter->setText("<b>");
  expect(detail->toPlainText() == rows.at(0), "literal model name match");
  filter->setText("no such feature");
  expect(detail->toPlainText().isEmpty(), "no false matches");
  expect(counter->text().startsWith("0 of 3"), "zero distinct from no dependents");
  expect(summary->text() == headline, "summary invariant under filter");
  filter->clear();
  expect(detail->toPlainText() == rows.join('\n'), "clear restores ordered complete report");
  expect(rows.size() == 3, "input immutable");
  dialog->close();
  auto* empty = dependencyReport(&parent, "Feature dependents (read-only)", "0 feature IDs", {});
  expect(!empty->findChild<QLineEdit*>("fuse720DependencySearch"), "zero report no misleading filter");
  expect(!empty->findChild<QPlainTextEdit*>("fuse720DependencyRows"), "zero report no fake rows");
  expect(empty->findChild<QLabel*>("fuse720DependencySummary")->text() == "0 feature IDs", "zero explicit");
  empty->close();
  std::cout << "PASS " << checks << "/" << checks << " actual Qt report assertions\n";
}
