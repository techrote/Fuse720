// SPDX-License-Identifier: MIT
#include <cmath>
#include <cstdio>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include "bundled_test.hpp"
#include "check_core.hpp"
#include "mitcad/geometry/profile.hpp"
#include "mitcad/geometry/revolve.hpp"
#include "../src/sweep.hpp"

namespace {
using namespace mitcad::geometry;
void conic_case(double b) {
  const double angle = std::atan(10.0 / b * std::tan(test::kPi / 16.0));
  const double c = std::cos(angle), s = std::sin(angle);
  const double reach = std::hypot(10.0*c, b*s);
  const gp_Ax1 axis(gp_Pnt(0,0,0), gp_Dir(-s,c,0));
  const gp_Pln plane(gp_Pnt(0,0,0),gp_Dir(0,0,1));
  for (double gap : {-0.01, 0.5}) {
    Segment seg;
    seg.kind = b == 10 ? SegmentKind::Circle : SegmentKind::Ellipse;
    seg.name = "rim";
    seg.center = gp_Pnt2d((reach+gap)*c,(reach+gap)*s);
    seg.radius = 10;
    seg.minor_radius = b;
    Region region{"conic",{Loop{{seg}}}};
    const auto face = make_profile(Frame(),region);
    CHECK(BRepCheck_Analyzer(face.face).IsValid());
    const auto sides = detail::axis_sides(face.face,plane,axis);
    std::printf("radii 10/%.0f gap %g: low %.12g high %.12g\n",b,gap,sides.low,sides.high);
    CHECK_NEAR_TOL(sides.low,gap,1e-9);
    CHECK_NEAR_TOL(sides.high,2*reach+gap,1e-9);
    CHECK(sides.straddles() == (gap < 0));
    const auto reversed = detail::axis_sides(face.face,plane,gp_Ax1(axis.Location(),axis.Direction().Reversed()));
    CHECK_NEAR_TOL(reversed.low,-sides.high,1e-9);
    CHECK_NEAR_TOL(reversed.high,-sides.low,1e-9);
    RevolveSpec spec;
    spec.feature = "axis";
    spec.regions = {region};
    spec.axis = axis;
    spec.angle1 = 2*test::kPi;
    if (gap < 0) {
      CHECK(test::throws_with([&]{revolve(spec);},"past the revolve axis"));
    } else {
      const auto solid = revolve(spec);
      CHECK(BRepCheck_Analyzer(solid->occt()).IsValid());
      GProp_GProps props;
      BRepGProp::VolumeProperties(solid->occt(),props);
      CHECK_NEAR_TOL(props.Mass(),2*test::kPi*test::kPi*10*b*(reach+gap),2e-6);
    }
  }
}
void trimmed_control() {
  Segment arc;
  arc.kind = SegmentKind::Arc;
  arc.name = "arc";
  arc.center = gp_Pnt2d(2,0);
  arc.radius = 10;
  arc.start_angle = 0;
  arc.end_angle = test::kPi/2;
  Segment chord;
  chord.name = "chord";
  chord.start = gp_Pnt2d(2,10);
  chord.end = gp_Pnt2d(12,0);
  const auto profile = make_profile(Frame(),Region{"trim",{Loop{{arc,chord}}}});
  const auto sides = detail::axis_sides(profile.face,gp_Pln(gp_Pnt(0,0,0),gp_Dir(0,0,1)),
      gp_Ax1(gp_Pnt(0,0,0),gp_Dir(0,1,0)));
  CHECK_NEAR_TOL(sides.low,2,1e-9);
  CHECK_NEAR_TOL(sides.high,12,1e-9);
  CHECK(!sides.straddles());
}
}
MITCAD_BUNDLED_TEST(revolve_conic_reach) {
  test::guarded("circle",[]{conic_case(10);});
  test::guarded("ellipse",[]{conic_case(8);});
  test::guarded("trimmed arc",trimmed_control);
  std::printf("Revolve conic reach: %d failures\n",test::failures);
  return test::failures == 0 ? 0 : 1;
}
