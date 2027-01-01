// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>

#include <BRepAdaptor_Surface.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <TopExp_Explorer.hxx>

#include "check_core.hpp"
#include "mitcad/geometry/primitive.hpp"
#include "mitcad/geometry/query.hpp"
#include "bundled_test.hpp"

namespace {
using namespace mitcad::geometry;

PrimitiveSpec tube(double offset, double wall) {
  PrimitiveSpec spec;
  spec.feature = "F1";
  spec.kind = PrimitiveKind::Tube;
  spec.a = 10.0;
  spec.b = spec.a - wall;
  spec.c = 20.0;
  spec.frame.origin = gp_Pnt(offset, offset * .7, -offset * .5);
  spec.frame.x_axis = gp_Dir(1, 1, 0);
  spec.frame.y_axis = gp_Dir(-1, 1, 2);
  return spec;
}

void valid_tube(double offset, double wall) {
  const auto spec = tube(offset,wall);
  const auto result = primitive(spec);
  CHECK(result != nullptr);
  if (!result) return;
  CHECK(BRepCheck_Analyzer(result->occt(), true, true).IsValid());
  TopExp_Explorer solids(result->occt(), TopAbs_SOLID);
  CHECK(solids.More());
  if (solids.More()) solids.Next();
  CHECK(!solids.More());
  CHECK(result->face_count() == 4);
  const double expected = test::kPi * (spec.a-spec.b) * (spec.a+spec.b) * spec.c;
  const double measured = volume(*result);
  // Explicit relative tolerance for the extremely small positive volume:
  // the ordinary test::near uses an absolute floor of one mm^3.
  CHECK(measured > 0.0);
  CHECK(std::abs(measured-expected) <= std::abs(expected)*1e-3);
  unsigned roles=0;
  for (int i=0; i<result->face_count(); ++i) {
    const auto &names=result->face_names(i);
    const BRepAdaptor_Surface surf(result->face(i));
    auto has=[&](const std::string &n) {
      return std::find(names.begin(),names.end(),n)!=names.end();
    };
    if (has("F1:side0")) {
      roles|=1;
      CHECK(surf.GetType()==GeomAbs_Cylinder);
      CHECK(std::abs(surf.Cylinder().Radius()-spec.a)<1e-9);
    }
    if (has("F1:side1")) {
      roles|=2;
      CHECK(surf.GetType()==GeomAbs_Cylinder);
      CHECK(std::abs(surf.Cylinder().Radius()-spec.b)<1e-9);
    }
    if (has("F1:bottom")) { roles|=4; CHECK(surf.GetType()==GeomAbs_Plane); }
    if (has("F1:top")) { roles|=8; CHECK(surf.GetType()==GeomAbs_Plane); }
  }
  CHECK(roles==15);
  std::printf("tube offset %.0f wall %.9g: volume %.12g expected %.12g, four named analytic faces\n",
              offset,wall,measured,expected);
}

void refusal(double wall) {
  bool rejected=false;
  try { (void)primitive(tube(0.0,wall)); }
  catch(const std::exception&) { rejected=true; }
  CHECK(rejected);
}
} // namespace

MITCAD_BUNDLED_TEST(primitive_tube_limit) {
  test::guarded("ordinary rotated tube", []{valid_tube(0.0,0.5);valid_tube(1e6,0.5);});
  // Positive control close to the tolerance where the ordinary Boolean
  // remains healthy; only the next test requires the fallback.
  test::guarded("near-wall ordinary control", []{valid_tube(0.0,5e-7);});
  test::guarded("false collapse repaired", []{valid_tube(0.0,2e-7);});
  test::guarded("translated false collapse repaired", []{valid_tube(1e6,2e-7);});
  test::guarded("below-confusion refusal", []{refusal(5e-8);});
  test::guarded("zero-wall refusal", []{refusal(0.0);});
  test::guarded("positive after refusal", []{valid_tube(0.0,0.5);});
  return test::failures ? 1 : 0;
}
