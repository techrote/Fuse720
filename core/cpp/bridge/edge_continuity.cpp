// SPDX-License-Identifier: MIT
#include "bridge/edge_continuity.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <Standard_Failure.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "mitcad/geometry/edge_continuity.hpp"
#include "mitcad_bridge/kernel/edge_continuity.h"

namespace mitcad::bridge {
namespace {

std::uint8_t sides_code(geometry::EdgeSides sides) {
  switch (sides) {
  case geometry::EdgeSides::Shared:
    return 0;
  case geometry::EdgeSides::Seam:
    return 1;
  case geometry::EdgeSides::Open:
    break;
  }
  return 2;
}

std::uint8_t class_code(geometry::ContinuityClass reached) {
  switch (reached) {
  case geometry::ContinuityClass::None:
    return 0;
  case geometry::ContinuityClass::G0:
    return 1;
  case geometry::ContinuityClass::G1:
    return 2;
  case geometry::ContinuityClass::G2:
    return 3;
  case geometry::ContinuityClass::Unmeasured:
    break;
  }
  return 4;
}

std::array<double, 3> xyz(const gp_Pnt& p) { return {p.X(), p.Y(), p.Z()}; }

} // namespace

rust::Vec<EdgeContinuityInfo> edge_continuity(const geometry::Shape& shape, rust::Slice<const rust::String> edges,
                                              rust::Slice<const rust::String> faces, const ContinuityParams& params) {
  std::vector<int> wanted;
  for (const rust::String& name : edges) {
    const std::vector<int> found = shape.find_edges(std::string(name));
    if (found.empty()) {
      throw std::invalid_argument("an edge asked about is not on the body");
    }
    wanted.insert(wanted.end(), found.begin(), found.end());
  }
  std::vector<int> face_indices;
  for (const rust::String& name : faces) {
    const std::vector<int> found = shape.find_faces(std::string(name));
    if (found.empty()) {
      throw std::invalid_argument("a face asked about is not on the body");
    }
    face_indices.insert(face_indices.end(), found.begin(), found.end());
  }
  if (!face_indices.empty()) {
    const std::vector<int> bounding = geometry::edges_of_faces(shape, face_indices);
    wanted.insert(wanted.end(), bounding.begin(), bounding.end());
    if (wanted.empty()) {
      throw std::invalid_argument("the faces asked about have no edges");
    }
  }
  geometry::ContinuityTolerances tolerances;
  tolerances.gap = params.gap;
  tolerances.angle = params.angle;
  tolerances.curvature = params.curvature;
  rust::Vec<EdgeContinuityInfo> out;
  for (const geometry::EdgeContinuity& measured :
       geometry::edge_continuity(shape, wanted, static_cast<int>(params.samples), tolerances)) {
    EdgeContinuityInfo info{};
    info.name = rust::String(measured.name);
    info.sides = sides_code(measured.sides);
    info.reached = class_code(measured.reached);
    info.samples = static_cast<std::uint32_t>(measured.samples);
    info.gap = measured.gap;
    info.angle = measured.angle;
    info.curvature = measured.curvature;
    info.curvature_share = measured.curvature_share;
    info.gap_at = xyz(measured.gap_at);
    info.angle_at = xyz(measured.angle_at);
    info.curvature_at = xyz(measured.curvature_at);
    for (const gp_Pnt& p : measured.points) {
      info.points.push_back(p.X());
      info.points.push_back(p.Y());
      info.points.push_back(p.Z());
    }
    out.push_back(std::move(info));
  }
  return out;
}

rust::Vec<std::uint32_t> inspect_named_circular_rim(const geometry::Shape& shape,
                                                   const NamedCircularRimInput& input) {
  rust::Vec<std::uint32_t> out;
  // Normalize by maximum component before constructing gp_Dir; finite but
  // extreme supplied normals must not overflow the OCCT direction norm.
  if (!std::isfinite(input.radius) || input.radius <= 0 || !std::isfinite(input.linear_tolerance) ||
      input.linear_tolerance <= 0 || !std::isfinite(input.angular_tolerance) ||
      input.angular_tolerance <= 0 || input.angular_tolerance >= 1e-3 ||
      input.radius <= input.linear_tolerance) return out;
  double scale = 0;
  for (std::size_t i = 0; i < 3; ++i) {
    if (!std::isfinite(input.center[i]) || !std::isfinite(input.normal[i])) return out;
    scale = std::max(scale, std::abs(input.normal[i]));
  }
  if (scale == 0) return out;
  const std::array<std::string, 2> faces{std::string(input.first_face), std::string(input.second_face)};
  try {
    const gp_Pnt center(input.center[0], input.center[1], input.center[2]);
    const gp_Dir normal(input.normal[0] / scale, input.normal[1] / scale, input.normal[2] / scale);
    const gp_Circ circle(gp_Ax2(center, normal), input.radius);
    const auto edges = geometry::find_complete_named_circular_rim(
        shape, circle, faces, input.linear_tolerance, input.angular_tolerance);
    out.reserve(edges.size());
    for (const int edge : edges) out.push_back(static_cast<std::uint32_t>(edge));
  } catch (const Standard_Failure&) {
    return {};
  }
  return out;
}

} // namespace mitcad::bridge
