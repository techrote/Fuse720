// SPDX-License-Identifier: MIT
// Periodic imported curve trims must not accumulate angle-wrap error and
// thereby disconnect otherwise exact closed profiles.
#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>

#include <BRepAdaptor_Curve.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>

#include "bundled_test.hpp"
#include "check_core.hpp"
#include "mitcad/geometry/extrude.hpp"
#include "mitcad/geometry/profile.hpp"
#include "mitcad/geometry/query.hpp"

namespace {
using namespace mitcad::geometry;
constexpr double tolerance = 1.e-7;
constexpr double period = 2.0 * test::kPi;

Segment conic(SegmentKind kind, double start, double end) {
  Segment s;
  s.kind = kind;
  s.name = "arc";
  s.center = gp_Pnt2d(0, 0);
  s.radius = 20.0;
  s.minor_radius = 10.0;
  s.start_angle = start;
  s.end_angle = end;
  return s;
}

void half_solid(const Frame& frame, SegmentKind kind, double start, double end, bool left) {
  Segment arc = conic(kind, start, end);
  const double b = kind == SegmentKind::Arc ? arc.radius : arc.minor_radius;
  const double from = left ? b : -b, to = -from;
  const BRepAdaptor_Curve curve(segment_edge(frame, arc));
  const gp_Pnt expected_start = frame.point(gp_Pnt2d(0.0, from));
  const gp_Pnt expected_end = frame.point(gp_Pnt2d(0.0, to));
  const double start_error = curve.Value(curve.FirstParameter()).Distance(expected_start);
  const double end_error = curve.Value(curve.LastParameter()).Distance(expected_end);
  std::printf("endpoint errors: %.12g / %.12g mm\n", start_error, end_error);
  CHECK(start_error < tolerance);
  CHECK(end_error < tolerance);
  CHECK_NEAR_TOL(curve.LastParameter() - curve.FirstParameter(), test::kPi, 1.e-8);
  Segment chord;
  chord.kind = SegmentKind::Line;
  chord.name = "chord";
  chord.start = gp_Pnt2d(0, to);
  chord.end = gp_Pnt2d(0, from);
  Region region{"half", {Loop{{arc, chord}}}};
  const double expected_area = test::kPi * arc.radius * b / 2.0;
  const ProfileFace profile = make_profile(frame, region, tolerance);
  CHECK(BRepCheck_Analyzer(profile.face).IsValid());
  CHECK(profile.edges.size() == 2);
  GProp_GProps area;
  BRepGProp::SurfaceProperties(profile.face, area);
  CHECK_NEAR_TOL(area.Mass(), expected_area, 1.e-8);
  ExtrudeSpec spec;
  spec.feature = "periodic";
  spec.frame = frame;
  spec.regions = {region};
  spec.direction = frame.normal();
  spec.start = 0;
  spec.end = 3;
  const auto solid = extrude(spec);
  CHECK(BRepCheck_Analyzer(solid->occt()).IsValid());
  GProp_GProps volume;
  BRepGProp::VolumeProperties(solid->occt(), volume);
  CHECK_NEAR_TOL(volume.Mass(), expected_area * 3, 1.e-8);
  CHECK_NEAR_TOL(mass_properties(*solid).volume, expected_area * 3, 1.e-8);
}

void full_trim(SegmentKind kind) {
  Segment arc = conic(kind, 0.3, 0.3 + period);
  const BRepAdaptor_Curve curve(segment_edge(Frame(), arc));
  CHECK_NEAR_TOL(curve.LastParameter() - curve.FirstParameter(), period, 1.e-10);
  CHECK(curve.Value(curve.FirstParameter()).Distance(curve.Value(curve.LastParameter())) < tolerance);
  Region region{"whole", {Loop{{arc}}}};
  const ProfileFace profile = make_profile(Frame(), region, tolerance);
  CHECK(BRepCheck_Analyzer(profile.face).IsValid());
  GProp_GProps area;
  BRepGProp::SurfaceProperties(profile.face, area);
  const double b = kind == SegmentKind::Arc ? arc.radius : arc.minor_radius;
  CHECK_NEAR_TOL(area.Mass(), test::kPi * arc.radius * b, 1.e-8);
}

bool refuses_nonfinite(SegmentKind kind, bool bad_start) {
  Segment arc = conic(kind, 0, test::kPi);
  if (bad_start) arc.start_angle = std::numeric_limits<double>::quiet_NaN();
  else arc.end_angle = std::numeric_limits<double>::quiet_NaN();
  try {
    (void)segment_edge(Frame(), arc);
  } catch (const std::invalid_argument& e) {
    return std::string(e.what()).find(bad_start ? "start angle" : "end angle") != std::string::npos;
  } catch (...) {
    return false; // The facade should reject invalid trim values before OCCT.
  }
  return false;
}
} // namespace

MITCAD_BUNDLED_TEST(periodic_conic_trim) {
  Frame tilted;
  tilted.origin = gp_Pnt(10, -4, 7);
  tilted.x_axis = gp_Dir(0, 1, 0);
  tilted.y_axis = gp_Dir(0, 0, 1);
  const double shifted = 50000.0 * period + test::kPi / 2.0;
  test::guarded("wrapped circle solid", [&] { half_solid(Frame(), SegmentKind::Arc, shifted, 3 * test::kPi / 2, true); });
  test::guarded("wrapped ellipse solid", [&] { half_solid(tilted, SegmentKind::EllipseArc, shifted, 3 * test::kPi / 2, true); });
  test::guarded("ordinary circle wrap", [&] { half_solid(Frame(), SegmentKind::Arc, 3 * test::kPi / 2, test::kPi / 2, false); });
  test::guarded("ordinary ellipse wrap", [&] { half_solid(tilted, SegmentKind::EllipseArc, 3 * test::kPi / 2, test::kPi / 2, false); });
  test::guarded("full period circle", [] { full_trim(SegmentKind::Arc); });
  test::guarded("full period ellipse", [] { full_trim(SegmentKind::EllipseArc); });
  for (auto kind : {SegmentKind::Arc, SegmentKind::EllipseArc}) {
    CHECK(refuses_nonfinite(kind, true));
    CHECK(refuses_nonfinite(kind, false));
  }
  std::printf("Periodic conic trim checks: %d failures\n", test::failures);
  return test::failures == 0 ? 0 : 1;
}