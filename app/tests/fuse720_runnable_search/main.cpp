// SPDX-License-Identifier: MIT
#include <QApplication>
#include <QCheckBox>
#include <QWidget>
#include <iostream>
#include "../../framework/Fuse720RunnableCommandSearch.hpp"

using namespace mitcad;
using namespace mitcad::fuse720;

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  int checks = 0, failed = 0;
  const auto check = [&](bool ok, const char* text) {
    ++checks;
    if (!ok) { ++failed; std::cerr << "FAIL: " << text << '\n'; }
  };
  QWidget parent;
  auto* a = makeRunnableSearchControl(WorkspaceProfile::A, &parent);
  check(a == nullptr, "A has no new widget");
  auto* b = makeRunnableSearchControl(WorkspaceProfile::B, &parent);
  check(b != nullptr, "B has real checkbox");
  if (!b) return 1;
  check(b->isHidden(), "initially hidden until search opens");
  check(!b->isChecked(), "initially unfiltered");
  check(b->objectName() == QStringLiteral("fuse720RunnableCommandSearch"), "stable identity");
  int toggles = 0;
  QObject::connect(b, &QCheckBox::toggled, &parent, [&] { ++toggles; });
  prepareRunnableSearch(b, false);
  check(!b->isHidden(), "ordinary search visible");
  check(!usesRunnableSearch(b, false), "default preserves stock");
  b->click();
  check(usesRunnableSearch(b, false) && toggles == 1, "explicit native click activates");
  check(!usesRunnableSearch(b, true), "recent always unfiltered");
  prepareRunnableSearch(b, true);
  check(b->isHidden() && !b->isChecked() && toggles == 1, "recent hides and resets with no callback");
  prepareRunnableSearch(b, false);
  check(!b->isHidden() && !b->isChecked() && toggles == 1, "new search resets silently");
  check(!usesRunnableSearch(nullptr, false), "A cannot activate");
  std::vector<search::Candidate> candidates(5);
  candidates[0].enabled = false;
  candidates[1].enabled = true;
  candidates[2].enabled = false;
  candidates[3].enabled = true;
  candidates[4].enabled = true;
  search::Listing stock;
  stock.rows = {0, 1, 2, 4, 3};
  stock.hint = QStringLiteral("Open a sketch first");
  const auto unchanged = runnableSearchListing(stock, candidates, false);
  check(unchanged.rows == stock.rows && unchanged.hint == stock.hint && unchanged.current == -1, "unfiltered listing exact");
  const auto filtered = runnableSearchListing(stock, candidates, true);
  check(filtered.rows == std::vector<int>({1, 4, 3}), "enabled registry indexes retained in stock order");
  check(filtered.hint == stock.hint, "strong unavailable match hint retained");
  check(filtered.current == -1, "Enter must not auto-run a weaker result");
  check(stock.rows.size() == 5 && !candidates[0].enabled && candidates[1].enabled, "snapshot unchanged");
  stock.hint.clear();
  stock.current = 1;
  const auto current = runnableSearchListing(stock, candidates, true);
  check(current.current == 0 && current.rows[current.current] == 1, "remaps old selected command");
  stock.current = 3;
  const auto later = runnableSearchListing(stock, candidates, true);
  check(later.current == 1 && later.rows[later.current] == 4, "remaps later selected index");
  stock.current = 0;
  check(runnableSearchListing(stock, candidates, true).current == -1, "hidden current is not replaced");
  stock.rows = {0, 2};
  stock.current = -1;
  const auto empty = runnableSearchListing(stock, candidates, true);
  check(empty.rows.empty() && !empty.hint.isEmpty() && empty.current == -1, "empty filtered result explains opt out");
  stock.hint = QStringLiteral("Open a sketch first");
  check(runnableSearchListing(stock, candidates, true).hint == stock.hint, "empty keeps actual mode hint");
  stock.rows.clear();
  stock.hint.clear();
  check(runnableSearchListing(stock, candidates, false).hint.isEmpty(), "stock empty search unchanged");
  check(!runnableSearchListing(stock, candidates, true).hint.isEmpty(), "filtered no matches understandable");
  stock.rows = {1, 3};
  stock.current = 0;
  candidates[1].enabled = false;
  check(runnableSearchListing(stock, candidates, true).current == -1, "stale disabled candidate rejected, no fallback");
  check(runnableSearchListing(stock, candidates, true).rows == std::vector<int>({3}), "fresh availability respected");
  check(b->toolTip().contains(QStringLiteral("Temporarily")), "honest transient tooltip");
  std::cout << "RUNNABLE_SEARCH_CHECKS " << checks-failed << "/" << checks << '\n';
  return failed ? 1 : 0;
}
