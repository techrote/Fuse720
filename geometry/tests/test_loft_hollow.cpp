// SPDX-License-Identifier: MIT
// A hollow loft (mitcad#3207): two sketch regions of one hole each, 30 mm
// apart, with different gaps between the outlines at the two ends. Rings of
// circles (R20 round R15 at z = 0, R12 round R10 at z = 30), edges merged and
// kept: one valid solid, its volume the outside's frustum less the opening's,
// the outer sides and the opening's sides named after their segments, each
// cap a ring of two loops (the outer outline and the hole's) of the area
// between them, the axis outside the solid all the way through (open at both
// ends). Holes that cannot make one are left out (mitcad#5245): a ring paired
// with a filled region either way round, a region of two holes beside a ring,
// and a surface loft (of two rings or of a ring and a filled region) loft the
// outer outlines, solid across the axis. End conditions and three rings are
// refused in words naming the sections with the holes; the outlines alone
// still loft as before.

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <BRepCheck_Analyzer.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <TopAbs.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>

#include "check.hpp"
#include "mitcad/geometry/loft.hpp"
#include "mitcad/geometry/naming.hpp"
#include "mitcad/geometry/query.hpp"
#include "bundled_test.hpp"

namespace test {
namespace {

namespace g = mitcad::geometry;

// A circle c<curve> round the origin, keyed as the sketch keys it.
Region round_region(int curve, double radius) {
  Region region = g::circle_region(0, 0, radius);
  region.loops[0].segments[0].name = "c" + std::to_string(curve);
  region.name = "r{c" + std::to_string(curve) + "}";
  return region;
}

int faces_called(const g::Shape& shape, const std::string& name) {
  int count = 0;
  for (int i = 0; i < shape.face_count(); ++i) {
    for (const std::string& held : shape.face_names(i)) {
      count += held == name ? 1 : 0;
    }
  }
  return count;
}

// The region `outer` with the outer loop of `hole` as its hole.
Region ring(Region outer, const Region& hole) {
  outer.loops.push_back(hole.loops.front());
  return outer;
}

g::LoftSection region_at(double z, const Region& region) {
  g::LoftSection section;
  section.frame.origin = gp_Pnt(0, 0, z);
  section.region = region;
  return section;
}

g::LoftSpec spec_of(const Region& bottom, const Region& top, bool merge) {
  g::LoftSpec spec;
  spec.feature = "F5";
  spec.sections = {region_at(0, bottom), region_at(30, top)};
  spec.merge_tangent = merge;
  return spec;
}

int count_of(const TopoDS_Shape& shape, TopAbs_ShapeEnum kind) {
  int count = 0;
  for (TopExp_Explorer it(shape, kind); it.More(); it.Next()) {
    ++count;
  }
  return count;
}

// The hollow loft's checks: valid, one solid, the volume, the named faces,
// each cap a ring of `start_area` and `end_area`, the axis outside.
void check_hollow(const g::Shape& body, double volume, double volume_tolerance, const std::vector<std::string>& sides,
                  const std::string& key, double start_area, double end_area, const char* what) {
  std::printf("%s: %d faces, volume %.9g (expected %.9g)\n", what, body.face_count(), g::volume(body), volume);
  CHECK(BRepCheck_Analyzer(body.occt()).IsValid());
  CHECK(count_of(body.occt(), TopAbs_SOLID) == 1);
  CHECK_NEAR_TOL(g::volume(body), volume, volume_tolerance);
  CHECK(body.face_count() == static_cast<int>(sides.size()) + 2);
  for (const std::string& side : sides) {
    CHECK(faces_called(body, g::face_name("F5", "side", side)) == 1);
  }
  const std::pair<const char*, double> caps[] = {{"start", start_area}, {"end", end_area}};
  for (const auto& [role, area] : caps) {
    const std::vector<int> found = body.find_faces(g::face_name("F5", role, key));
    CHECK(found.size() == 1);
    if (found.size() != 1) {
      continue;
    }
    const TopoDS_Face cap = body.face(found.front());
    // The rim follows both outlines: the outer one and the hole's.
    CHECK(count_of(cap, TopAbs_WIRE) == 2);
    CHECK_NEAR_TOL(g::faces_area({cap}), area, 1e-6);
  }
  // The opening runs through: the axis is outside the solid at both ends
  // and in between.
  for (const double z : {0.0, 0.01, 15.0, 29.99, 30.0}) {
    BRepClass3d_SolidClassifier inside(body.occt(), gp_Pnt(0, 0, z), 1e-7);
    CHECK(inside.State() == TopAbs_OUT);
  }
}

void test_circles() {
  const Region bottom = ring(round_region(1, 20), round_region(2, 15));
  const Region top = ring(round_region(1, 12), round_region(2, 10));
  // The outer frustum less the opening's, pi h / 3 (R^2 + R r + r^2).
  const double volume = kPi * 10.0 * ((400 + 240 + 144) - (225 + 150 + 100));
  for (const bool merge : {true, false}) {
    const ShapePtr body = g::loft(spec_of(bottom, top, merge));
    check_hollow(*body, volume, 1e-4, {"c1", "c2"}, "r{c1}", kPi * (400 - 225), kPi * (144 - 100),
                 merge ? "circle rings, merged" : "circle rings, kept");
  }
}

// The loft of the outer outlines R20 at z = 0 and R12 at z = 30 alone
// (mitcad#5245): one valid solid, the outer frustum, solid across the axis,
// its side and caps named after the outer circle, no opening's side.
void check_outlines(const g::Shape& body, const char* what) {
  const double volume = kPi * 10.0 * (400 + 240 + 144);
  std::printf("%s: %d faces, volume %.9g (expected %.9g)\n", what, body.face_count(), g::volume(body), volume);
  CHECK(BRepCheck_Analyzer(body.occt()).IsValid());
  CHECK(count_of(body.occt(), TopAbs_SOLID) == 1);
  CHECK_NEAR_TOL(g::volume(body), volume, 1e-4);
  CHECK(body.face_count() == 3);
  CHECK(faces_called(body, g::face_name("F5", "side", "c1")) == 1);
  CHECK(faces_called(body, g::face_name("F5", "side", "c2")) == 0);
  for (const char* role : {"start", "end"}) {
    const std::vector<int> found = body.find_faces(g::face_name("F5", role, "r{c1}"));
    CHECK(found.size() == 1);
    if (found.size() == 1) {
      CHECK(count_of(body.face(found.front()), TopAbs_WIRE) == 1);
    }
  }
  BRepClass3d_SolidClassifier inside(body.occt(), gp_Pnt(0, 0, 15), 1e-7);
  CHECK(inside.State() == TopAbs_IN);
}

// Holes that cannot make a hollow loft are left out (mitcad#5245): each
// region lofts its outer outline.
void test_holes_left_out() {
  const Region bottom = ring(round_region(1, 20), round_region(2, 15));
  const Region top = ring(round_region(1, 12), round_region(2, 10));
  // A ring paired with a filled region, either way round.
  for (const bool merge : {true, false}) {
    check_outlines(*g::loft(spec_of(bottom, round_region(1, 12), merge)), "ring to a filled circle");
    check_outlines(*g::loft(spec_of(round_region(1, 20), top, merge)), "filled circle to a ring");
  }
  // A region of two holes beside a ring.
  Region holes = ring(ring(round_region(1, 20), round_region(2, 15)), round_region(3, 1));
  holes.loops[1].segments[0].center = gp_Pnt2d(17, 0);
  holes.loops[1].segments[0].radius = 1;
  holes.loops[2].segments[0].center = gp_Pnt2d(-17, 0);
  check_outlines(*g::loft(spec_of(holes, top, false)), "two holes to a ring");
  // A surface: the side through the outer outlines alone, for two rings
  // and for a ring with a filled circle; pi (R + r) times the slant.
  const double side = kPi * 32.0 * std::sqrt(900.0 + 64.0);
  for (const bool filled : {false, true}) {
    g::LoftSpec sheet = spec_of(bottom, filled ? round_region(1, 12) : top, false);
    sheet.solid = false;
    const ShapePtr surface = g::loft(sheet);
    std::printf("surface, %s: %d faces, area %.9g (expected %.9g)\n", filled ? "ring to a filled circle" : "two rings",
                surface->face_count(), g::mass_properties(*surface).area, side);
    CHECK(BRepCheck_Analyzer(surface->occt()).IsValid());
    CHECK(count_of(surface->occt(), TopAbs_SOLID) == 0);
    CHECK(surface->face_count() == 1);
    CHECK(faces_called(*surface, g::face_name("F5", "side", "c1")) == 1);
    CHECK_NEAR_TOL(g::mass_properties(*surface).area, side, 1e-5);
  }
}

// Fuse720 opt-in strict correspondence: reordered loops and independent
// sketch keys are not a reason to cross passages. The original legacy
// tests above/below continue to exercise the empty-correspondence behavior.
void test_strict_correspondence() {
  // Three circular sections at different elevations. Deliberately reorder
  // just the middle region's holes.
  const auto section = [](int id, double z, double outer_r, double x, double ar, double br, bool reverse) {
    Region a = round_region(id + 1, ar);
    Region b = round_region(id + 2, br);
    a.loops[0].segments[0].center = gp_Pnt2d(-x, 0);
    b.loops[0].segments[0].center = gp_Pnt2d(x, 0);
    Region outer = round_region(id, outer_r);
    return region_at(z, reverse ? ring(ring(outer, b), a) : ring(ring(outer, a), b));
  };
  g::LoftSpec spec;
  spec.feature = "F5";
  spec.sections = {section(100, 0, 22, 8, 3, 2, false), section(200, 15, 19, 7, 4, 2.5, true),
                   section(300, 40, 24, 9, 3.5, 3, false)};
  spec.hollow_loop_matches = {{"c101", "c201", "c301"}, {"c102", "c202", "c302"}};
  for (const bool ruled : {true, false}) {
    spec.ruled = ruled;
    const ShapePtr body = g::loft(spec);
    CHECK(BRepCheck_Analyzer(body->occt()).IsValid());
    CHECK(count_of(body->occt(), TopAbs_SOLID) == 1);
    if (ruled) {
      // Analytic sum of circular frusta, less the two independent paths.
      CHECK_NEAR_TOL(g::volume(*body), 53785.37524809172, 1e-3);
    }
    for (const double z : {0.01, 5.0, 14.99, 15.0, 15.01, 25.0, 39.99}) {
      for (const double x : {-8.0, 8.0}) {
        BRepClass3d_SolidClassifier classifier(body->occt(), gp_Pnt(x, 0, z), 1e-7);
        CHECK(classifier.State() == TopAbs_OUT);
      }
      BRepClass3d_SolidClassifier web(body->occt(), gp_Pnt(0, 0, z), 1e-7);
      CHECK(web.State() == TopAbs_IN);
    }
    for (const auto& [role, key] : {std::pair<const char*, const char*>{"start", "r{c100}"},
                                   {"end", "r{c300}"}}) {
      const auto caps = body->find_faces(g::face_name(spec.feature, role, key));
      CHECK(caps.size() == 1);
      if (caps.size() == 1) {
        CHECK(count_of(body->face(caps.front()), TopAbs_WIRE) == 3);
      }
    }
    g::LoftSpec reversed = spec;
    std::swap(reversed.hollow_loop_matches[0], reversed.hollow_loop_matches[1]);
    const ShapePtr other = g::loft(reversed);
    CHECK_NEAR_TOL(g::volume(*other), g::volume(*body), 1e-3);
    g::LoftSpec one = spec;
    one.hollow_loop_matches.pop_back();
    one.sections[0].region.loops.erase(one.sections[0].region.loops.begin() + 2);
    one.sections[1].region.loops.erase(one.sections[1].region.loops.begin() + 1);
    one.sections[2].region.loops.erase(one.sections[2].region.loops.begin() + 2);
    const ShapePtr single = g::loft(one);
    CHECK(BRepCheck_Analyzer(single->occt()).IsValid());
    CHECK(count_of(single->occt(), TopAbs_SOLID) == 1);
    BRepClass3d_SolidClassifier open(single->occt(), gp_Pnt(-8, 0, 5), 1e-7);
    BRepClass3d_SolidClassifier filled(single->occt(), gp_Pnt(8, 0, 5), 1e-7);
    CHECK(open.State() == TopAbs_OUT);
    CHECK(filled.State() == TopAbs_IN);
    g::LoftSpec missing = spec;
    missing.hollow_loop_matches.pop_back();
    CHECK(throws_with([&] { g::loft(missing); }, "unmatched hollow opening"));
    g::LoftSpec repeated = spec;
    repeated.hollow_loop_matches[1] = repeated.hollow_loop_matches[0];
    CHECK(throws_with([&] { g::loft(repeated); }, "ambiguous or repeated hole segment"));
    g::LoftSpec crossed = spec;
    std::swap(crossed.hollow_loop_matches[0][1], crossed.hollow_loop_matches[1][1]);
    CHECK(throws_with([&] { g::loft(crossed); }, "overlap or touch"));
    g::LoftSpec malformed = spec;
    malformed.hollow_loop_matches[0].pop_back();
    CHECK(throws_with([&] { g::loft(malformed); }, "one segment per section"));
    // Tangent openings and outer-wall contact must not produce a partial
    // solid. Earlier profile validation may also refuse them.
    g::LoftSpec touching = spec;
    for (std::size_t i = 0; i < touching.sections.size(); ++i) {
      auto& loops = touching.sections[i].region.loops;
      Segment& a = loops[i == 1 ? 2 : 1].segments[0];
      Segment& b = loops[i == 1 ? 1 : 2].segments[0];
      a.center = gp_Pnt2d(-2, 0);
      b.center = gp_Pnt2d(2, 0);
      a.radius = b.radius = 2;
    }
    CHECK(throws_with([&] { g::loft(touching); }, ""));
    g::LoftSpec outside = spec;
    for (std::size_t i = 0; i < outside.sections.size(); ++i) {
      auto& loops = outside.sections[i].region.loops;
      Segment& hole = loops[i == 1 ? 2 : 1].segments[0];
      hole.center = gp_Pnt2d(loops[0].segments[0].radius - hole.radius, 0);
      loops[i == 1 ? 1 : 2].segments[0].center = gp_Pnt2d(-8, 0);
    }
    CHECK(throws_with([&] { g::loft(outside); }, ""));
    // Rebuild the last valid edit after the refused candidates.
    CHECK_NEAR_TOL(g::volume(*g::loft(spec)), g::volume(*body), 1e-3);
  }
}

// Rectangular three-section counterpart: side keys of the first section
// are distinct even when the middle loop order changes. A ruled side is
// split at the middle section; a smooth side spans the whole height.
// This tests the actual facade, rather than the independent OCP oracle.
void test_strict_rectangular_names() {
  const auto rect = [](const std::string& key, double x, double y, double w, double h) {
    Region r = g::rectangle_region(x - w / 2.0, y - h / 2.0, w, h);
    r.name = key;
    for (std::size_t i = 0; i < r.loops[0].segments.size(); ++i) {
      r.loops[0].segments[i].name = key + "_" + std::to_string(i);
    }
    return r;
  };
  g::LoftSpec spec;
  spec.feature = "F5";
  spec.sections = {
      region_at(0, ring(ring(rect("outer0", 0, 0, 50, 34), rect("left0", -11, 0, 6, 11)),
                        rect("right0", 10, -1, 9, 5))),
      region_at(14, ring(ring(rect("outer1", 1, 2, 38, 31), rect("right1", 10, 2, 7, 9)),
                         rect("left1", -9, 1, 8, 6))),
      region_at(39, ring(ring(rect("outer2", -2, 1, 54, 36), rect("left2", -12, 3, 10, 6)),
                         rect("right2", 9, 2, 5, 11)))};
  spec.hollow_loop_matches = {{"left0_0", "left1_0", "left2_0"},
                              {"right0_0", "right1_0", "right2_0"}};
  const auto named = [&](const g::Shape& body, bool ruled) {
    CHECK(BRepCheck_Analyzer(body.occt()).IsValid());
    CHECK(count_of(body.occt(), TopAbs_SOLID) == 1);
    std::vector<int> ownership(static_cast<std::size_t>(body.face_count()), 0);
    for (const std::string prefix : {"outer0", "left0", "right0"}) {
      for (int edge = 0; edge < 4; ++edge) {
        const auto sides = body.find_faces(g::face_name("F5", "side", prefix + "_" + std::to_string(edge)));
        CHECK(sides.size() == static_cast<std::size_t>(ruled ? 2 : 1));
        for (int i : sides) ++ownership[static_cast<std::size_t>(i)];
      }
    }
    for (const auto& [role, key, cap_area] :
         {std::tuple<const char*, const char*, double>{"start", "outer0", 1589},
          {"end", "outer2", 1829}}) {
      const auto caps = body.find_faces(g::face_name("F5", role, key));
      CHECK(caps.size() == 1);
      if (caps.size() == 1) {
        ++ownership[static_cast<std::size_t>(caps[0])];
        const TopoDS_Face cap = body.face(caps[0]);
        CHECK(count_of(cap, TopAbs_WIRE) == 3);
        CHECK_NEAR_TOL(g::faces_area({cap}), cap_area, 1e-6);
      }
    }
    for (int owners : ownership) CHECK(owners == 1);
  };
  for (bool ruled : {true, false}) {
    spec.ruled = ruled;
    const ShapePtr body = g::loft(spec);
    named(*body, ruled);
    if (ruled) CHECK_NEAR_TOL(g::volume(*body), 54316.0, 1e-3);
    g::LoftSpec reverse = spec;
    std::swap(reverse.hollow_loop_matches[0], reverse.hollow_loop_matches[1]);
    const ShapePtr reversed = g::loft(reverse);
    named(*reversed, ruled);
    CHECK_NEAR_TOL(g::volume(*body), g::volume(*reversed), 1e-3);
    g::LoftSpec edit = spec;
    edit.sections[1].region.loops[2] = rect("left1", -8, 1, 9, 6).loops[0];
    named(*g::loft(edit), ruled);
    g::LoftSpec duplicate = spec;
    duplicate.sections[0].region.loops[2].segments[1].name = "left0_1";
    CHECK(throws_with([&] { g::loft(duplicate); }, "ambiguous"));
    g::LoftSpec sheet = spec;
    sheet.solid = false;
    CHECK(throws_with([&] { g::loft(sheet); }, "open solid sketch sections"));
    for (const auto kind : {g::LoftSection::Kind::Face, g::LoftSection::Kind::Point, g::LoftSection::Kind::Chain}) {
      g::LoftSpec unsupported = spec;
      unsupported.sections[1].kind = kind;
      CHECK(throws_with([&] { g::loft(unsupported); }, "region with holes"));
    }
    named(*g::loft(spec), ruled);
  }
}

void test_refusals() {
  const Region bottom = ring(round_region(1, 20), round_region(2, 15));
  const Region top = ring(round_region(1, 12), round_region(2, 10));
  // End conditions, naming both sections, which have the holes.
  g::LoftSpec directed = spec_of(bottom, top, false);
  directed.start.kind = g::LoftEnd::Kind::Direction;
  CHECK(throws_with([&] { g::loft(directed); }, "sections 1 and 2: unsupported: end conditions of a hollow loft"));
  // Three rings.
  g::LoftSpec three = spec_of(bottom, top, false);
  three.sections.push_back(region_at(60, ring(round_region(1, 15), round_region(2, 5))));
  CHECK(throws_with([&] { g::loft(three); },
                    "sections 1, 2 and 3: unsupported: a hollow loft through more than two sections"));
  // The outlines alone loft as before: the outer frustum.
  const ShapePtr solid = g::loft(spec_of(round_region(1, 20), round_region(1, 12), false));
  check_outlines(*solid, "outlines alone");
}

} // namespace
} // namespace test

MITCAD_BUNDLED_TEST(loft_hollow) {
  test::guarded("circle rings", test::test_circles);
  test::guarded("holes left out", test::test_holes_left_out);
  test::guarded("refusals", test::test_refusals);
  test::guarded("strict hole correspondence", test::test_strict_correspondence);
  test::guarded("strict rectangular names", test::test_strict_rectangular_names);
  if (test::failures == 0) {
    std::puts("test_loft_hollow: all checks passed");
  }
  return test::failures == 0 ? 0 : 1;
}
