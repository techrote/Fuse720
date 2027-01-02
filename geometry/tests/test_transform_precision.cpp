// SPDX-License-Identifier: MIT
// An affine scaling/shear edit must not become an approximate rigid move
// merely because its coefficients differ from a rigid matrix by a tiny amount.
#include <cmath>
#include <cstdio>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <GProp_GProps.hxx>

#include "bundled_test.hpp"
#include "check_core.hpp"
#include "mitcad/geometry/query.hpp"
#include "mitcad/geometry/shape.hpp"
#include "mitcad/geometry/transform.hpp"

namespace {
using namespace mitcad::geometry;
constexpr double x = 100000.0, y = 60000.0, z = 1000.0;
constexpr double delta = 2.0e-10;

double independent_volume(const Shape& body) {
  GProp_GProps properties;
  BRepGProp::VolumeProperties(body.occt(), properties);
  return properties.Mass();
}

void check_affine(const Shape& source, const Affine& map, double expected_volume,
                  double expected_x, double expected_y, double expected_z, bool expect_motion = false) {
  for (bool by_location : {false, true}) {
    const auto result = by_location ? move_shape(source, map) : transform_shape(source, map);
    CHECK(BRepCheck_Analyzer(result->occt()).IsValid());
    CHECK(result->measured().has_value() == expect_motion);
    const auto properties = mass_properties(*result);
    const auto bounds = bounding_box(*result);
    CHECK(!bounds.empty);
    CHECK_NEAR_TOL(properties.volume, expected_volume, 1e-12);
    CHECK_NEAR_TOL(independent_volume(*result), expected_volume, 1e-12);
    CHECK_NEAR_TOL(properties.volume, independent_volume(*result), 1e-12);
    CHECK(std::abs(bounds.max.X() - bounds.min.X() - expected_x) < 2e-7);
    CHECK(std::abs(bounds.max.Y() - bounds.min.Y() - expected_y) < 2e-7);
    CHECK(std::abs(bounds.max.Z() - bounds.min.Z() - expected_z) < 2e-7);
    std::printf("move=%d volume=%.12g independent=%.12g width=%.12g height=%.12g depth=%.12g\n",
                int(by_location), properties.volume, independent_volume(*result),
                bounds.max.X()-bounds.min.X(), bounds.max.Y()-bounds.min.Y(),
                bounds.max.Z()-bounds.min.Z());
  }
}

void test_transform_precision() {
  const Shape source(BRepPrimAPI_MakeBox(x, y, z).Shape());
  const double base = x*y*z;
  CHECK_NEAR_TOL(volume(source), base, 1e-12); // primes shared measures
  Affine uniform;
  const double s = 1.0 + delta;
  uniform.linear = {{{s, 0, 0}, {0, s, 0}, {0, 0, s}}};
  check_affine(source, uniform, base*s*s*s, x*s, y*s, z*s);
  Affine uneven;
  uneven.linear[0][0] = s;
  check_affine(source, uneven, base*s, x*s, y, z);
  Affine shear;
  shear.linear[0][1] = delta;
  check_affine(source, shear, base, x+delta*y, y, z);
  Affine rigid;
  rigid.linear = {{{0, -1, 0}, {1, 0, 0}, {0, 0, 1}}};
  rigid.translation = {1e3, 2e3, 3e3};
  check_affine(source, rigid, base, y, x, z, true);
  const double c = std::cos(0.713), sn = std::sin(0.713);
  Affine rotated;
  rotated.linear = {{{c, -sn, 0}, {sn, c, 0}, {0, 0, 1}}};
  rotated.translation = {-3700.0, 4200.0, 75.0};
  check_affine(source, rotated, base, c*x+sn*y, sn*x+c*y, z, true);
  Affine reflected;
  reflected.linear = {{{-1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
  check_affine(source, reflected, base, x, y, z);
  Affine scale;
  scale.linear = {{{0.9, 0, 0}, {0, 0.9, 0}, {0, 0, 0.9}}};
  check_affine(source, scale, base*0.9*0.9*0.9, x*0.9, y*0.9, z*0.9);
  CHECK_NEAR_TOL(volume(source), base, 1e-12);
  CHECK_NEAR_TOL(independent_volume(source), base, 1e-12);
  Affine flattened;
  flattened.linear[2][2] = 0.0;
  CHECK(test::throws_with([&] { transform_shape(source, flattened); }, "flattens the shape"));
  CHECK(test::throws_with([&] { move_shape(source, flattened); }, "flattens the shape"));
}
}

MITCAD_BUNDLED_TEST(transform_precision) {
  test::guarded("near-rigid affine precision", test_transform_precision);
  return test::failures == 0 ? 0 : 1;
}
