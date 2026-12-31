// SPDX-License-Identifier: MIT
// Direct test of the production period/cycle helper, build without OCCT.
#include <cstdio>
#include <limits>
#include "../src/circular_rim_union.hpp"
using mitcad::geometry::detail::RimArc;
using mitcad::geometry::detail::complete_circular_rim;
int main() {
  const double pi = 3.14159265358979323846, p = 2*pi, t = 1e-8;
  int failed = 0, count = 0;
  auto check = [&](const char* name, const std::vector<RimArc>& arcs, bool expected, double tol = 1e-8) {
    ++count;
    if (complete_circular_rim(arcs, tol) != expected) { ++failed; std::printf("FAIL %s\n", name); }
  };
  check("single closed", {{0,0,.3,p}}, true);
  check("single split at distinct vertex", {{0,1,0,p}}, false);
  check("two halves", {{0,1,0,pi},{1,0,pi,pi}}, true);
  check("reordered, wrap seam", {{2,0,1.5*pi,.5*pi},{0,1,0,.5*pi},{1,2,.5*pi,pi}}, true);
  check("irregular seam wrapping", {{0,1,1.7*pi,.7*pi},{1,2,.4*pi,.9*pi},{2,0,1.3*pi,.4*pi}}, true);
  check("reversed graph", {{1,0,0,pi},{0,1,pi,pi}}, true);
  check("same length overlap and gap", {{0,1,0,pi},{1,0,.5*pi,pi}}, false);
  check("disconnected equal geometric endpoints", {{0,1,0,pi},{2,3,pi,pi}}, false);
  check("disconnected double loops", {{0,1,0,pi/2},{1,0,pi/2,pi/2},{2,3,pi,pi/2},{3,2,1.5*pi,pi/2}}, false);
  check("missing arc", {{0,1,0,pi}}, false);
  check("duplicate arc", {{0,1,0,pi},{0,1,0,pi},{1,0,pi,pi}}, false);
  check("branching cycle", {{0,1,0,pi/2},{1,0,pi/2,pi/2},{0,2,pi,pi/2},{2,0,1.5*pi,pi/2}}, false);
  check("degenerate", {{0,1,0,0},{1,0,0,p}}, false);
  check("negative sweep", {{0,0,0,-p}}, false);
  check("nan", {{0,0,std::numeric_limits<double>::quiet_NaN(),p}}, false);
  check("empty", {}, false);
  check("invalid tolerance", {{0,0,0,p}}, false, t*0);
  check("hidden extra period", {{0,0,0,2*p}}, false);
  check("tiny numerical seam", {{0,1,0,pi},{1,0,pi+t/4,pi}}, true);
  std::printf("circular rim union: %d/%d passed\n", count-failed, count);
  return failed ? 1 : 0;
}
