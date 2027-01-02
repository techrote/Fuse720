// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace mitcad::geometry::detail {
// Native adaptor supplies unique underlying vertex indices, normalized arc
// start (radians in reference basis), and positive sweep. Validate one simple
// closed topological cycle and exactly one full, non-overlapping period.
// No geometric endpoint welding: equal points with distinct vertices are not
// assumed connected. An arc direction is already normalized by the adaptor.
struct RimArc { int first_vertex, last_vertex; double start, sweep; };
inline bool complete_circular_rim(const std::vector<RimArc>& arcs, double tolerance) {
  constexpr double period = 6.283185307179586476925286766559;
  if (arcs.empty() || !std::isfinite(tolerance) || tolerance <= 0 || tolerance >= 1e-3) return false;
  std::map<int,std::vector<int>> graph;
  std::vector<std::pair<double,double>> ranges;
  double total = 0;
  for (const auto& a : arcs) {
    if (a.first_vertex < 0 || a.last_vertex < 0 || !std::isfinite(a.start) || !std::isfinite(a.sweep) ||
        a.sweep <= tolerance || a.sweep > period + tolerance) return false;
    graph[a.first_vertex].push_back(a.last_vertex);
    graph[a.last_vertex].push_back(a.first_vertex);
    total += a.sweep;
    if (a.sweep >= period - tolerance) {
      if (arcs.size() != 1 || a.first_vertex != a.last_vertex) return false;
      ranges.emplace_back(0, period);
      continue;
    }
    if (a.first_vertex == a.last_vertex) return false;
    double start = std::fmod(a.start, period);
    if (start < 0) start += period;
    const double end = start + a.sweep;
    ranges.emplace_back(start, std::min(end, period));
    if (end > period) ranges.emplace_back(0, end - period);
  }
  if (std::abs(total - period) > tolerance) return false;
  for (const auto& entry : graph) if (entry.second.size() != 2) return false;
  std::set<int> visited;
  std::vector<int> todo{graph.begin()->first};
  while (!todo.empty()) {
    const int v = todo.back(); todo.pop_back();
    if (visited.insert(v).second) for (int next : graph.at(v)) todo.push_back(next);
  }
  if (visited.size() != graph.size()) return false;
  std::sort(ranges.begin(), ranges.end());
  double covered = 0, gaps = 0, overlaps = 0;
  for (const auto& interval : ranges) {
    if (interval.first > covered) gaps += interval.first - covered;
    else overlaps += std::min(covered, interval.second) - interval.first;
    covered = std::max(covered, interval.second);
  }
  gaps += period - covered;
  return gaps <= tolerance && overlaps <= tolerance;
}
} // namespace mitcad::geometry::detail
