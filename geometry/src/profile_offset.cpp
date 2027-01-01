// SPDX-License-Identifier: MIT
// Profile offsets (mitcad#3211): sketch regions offset in their sketch plane
// for a solid Extrude or Revolve. The region's face is offset as a thin
// wall's along a profile is (sweep.cpp, offset_outlines: OCCT's wire offset
// with sharp corners), and each outline read back as a loop of segments
// named after the segments they come from.

#include "mitcad/geometry/profile_offset.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>

#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <NCollection_List.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <GeomAbs_Shape.hxx>
#include <GeomConvert.hxx>
#include <GeomConvert_ApproxCurve.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Geom_BezierCurve.hxx>
#include <Geom_Circle.hxx>
#include <Geom_Conic.hxx>
#include <Geom_Curve.hxx>
#include <Geom_Line.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <Precision.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Circ.hxx>
#include <gp_Vec.hxx>

#include "mitcad/geometry/cancel.hpp"
#include "sweep.hpp"
#include "util.hpp"

namespace mitcad::geometry {
namespace {

constexpr double kTwoPi = 6.28318530717958647692;
// How far a curve other than a line or a circle may lie from its exact
// offset (an offset of a B-spline or an ellipse is no curve of its kind).
constexpr double kTolerance = 1.0e-6;

const char* const kCannot = "the profile offset cannot be made at this distance: try a smaller one";
const char* const kNothingLeft =
    "the inward profile offset is larger than the profile allows: nothing of it would be left";
const char* const kSplit =
    "the inward profile offset splits a profile into separate pieces: use a smaller offset, or select "
    "the pieces' areas in the sketch as profiles of their own";

// A size as the refusals write it: to a thousandth of a millimetre, without
// trailing zeros ("2.5").
std::string size_text(double value) {
  char text[32];
  std::snprintf(text, sizeof text, "%.3f", value);
  std::string said = text;
  while (!said.empty() && said.back() == '0') {
    said.pop_back();
  }
  if (!said.empty() && said.back() == '.') {
    said.pop_back();
  }
  return said;
}

// The refusal of an inward offset that grows a hole into the outline of
// the `area` ("profile" or "face"), from the size where that starts when
// it is known (mitcad#4079). The texts are the model's message templates
// KernelError::PROFILE_OFFSET_HOLE_REACHES_* and
// profile_offset_hole_reaches_*_from (core/model-base/src/kernel.rs): keep
// them the same.
std::string reach_message(const char* area, const std::optional<double>& from) {
  std::string said = std::string("the inward profile offset makes a hole reach the ") + area + "'s outline";
  if (from) {
    said += " from " + size_text(*from) + " mm on";
  }
  return said + ", which would open up or split the " + area + ": use a smaller offset";
}

// The shortest distance between two shapes, if OCCT finds it.
std::optional<double> gap_between(const TopoDS_Shape& a, const TopoDS_Shape& b) {
  try {
    BRepExtrema_DistShapeShape distance(a, b);
    if (distance.IsDone()) {
      return distance.Value();
    }
  } catch (const Standard_Failure&) {
  }
  return std::nullopt;
}

// A point of the frame's plane in sketch coordinates.
gp_Pnt2d flat(const Frame& frame, const gp_Pnt& p) {
  const gp_Vec v(frame.origin, p);
  return gp_Pnt2d(v.Dot(gp_Vec(frame.x_axis)), v.Dot(gp_Vec(frame.y_axis)));
}

double angle_of(const gp_Pnt2d& center, const gp_Pnt2d& p) {
  return std::atan2(p.Y() - center.Y(), p.X() - center.X());
}

// A B-spline of the frame's plane in sketch coordinates: the frame's map
// is affine, so its poles mapped are the curve mapped.
Segment spline_segment(const Frame& frame, const occ::handle<Geom_BSplineCurve>& spline) {
  Segment s;
  s.kind = SegmentKind::BSpline;
  s.degree = spline->Degree();
  s.periodic = spline->IsPeriodic();
  for (int i = 1; i <= spline->NbPoles(); ++i) {
    s.poles.push_back(flat(frame, spline->Pole(i)));
    if (spline->IsRational()) {
      s.weights.push_back(spline->Weight(i));
    }
  }
  for (int i = 1; i <= spline->NbKnots(); ++i) {
    s.knots.push_back(spline->Knot(i));
    s.multiplicities.push_back(spline->Multiplicity(i));
  }
  return s;
}

// The edge, which lies in the frame's plane, as a segment in sketch
// coordinates: a line or a circle exactly, an arc counter-clockwise about
// the sketch normal; any other curve as a B-spline, exact for a conic or a
// spline, within kTolerance of an offset curve.
Segment edge_segment(const Frame& frame, const TopoDS_Edge& edge) {
  TopLoc_Location location;
  double first = 0.0;
  double last = 0.0;
  occ::handle<Geom_Curve> curve = BRep_Tool::Curve(edge, location, first, last);
  if (curve.IsNull()) {
    throw std::invalid_argument(kCannot);
  }
  if (!location.IsIdentity()) {
    curve = occ::down_cast<Geom_Curve>(curve->Transformed(location.Transformation()));
  }
  occ::handle<Geom_Curve> basis = curve;
  while (const auto trimmed = occ::down_cast<Geom_TrimmedCurve>(basis)) {
    basis = trimmed->BasisCurve();
  }
  Segment s;
  if (!occ::down_cast<Geom_Line>(basis).IsNull()) {
    s.kind = SegmentKind::Line;
    s.start = flat(frame, basis->Value(first));
    s.end = flat(frame, basis->Value(last));
    return s;
  }
  if (const auto circle = occ::down_cast<Geom_Circle>(basis)) {
    const gp_Circ c = circle->Circ();
    s.center = flat(frame, c.Location());
    s.radius = c.Radius();
    const gp_Pnt2d a = flat(frame, basis->Value(first));
    const gp_Pnt2d b = flat(frame, basis->Value(last));
    if (last - first >= kTwoPi - 1.0e-9) {
      s.kind = SegmentKind::Circle;
      s.rotation = angle_of(s.center, a);
      return s;
    }
    s.kind = SegmentKind::Arc;
    const bool counter_clockwise = c.Axis().Direction().Dot(frame.normal()) > 0.0;
    s.start_angle = angle_of(s.center, counter_clockwise ? a : b);
    s.end_angle = angle_of(s.center, counter_clockwise ? b : a);
    return s;
  }
  const occ::handle<Geom_TrimmedCurve> piece = new Geom_TrimmedCurve(basis, first, last);
  occ::handle<Geom_BSplineCurve> spline;
  if (!occ::down_cast<Geom_BSplineCurve>(basis).IsNull() || !occ::down_cast<Geom_BezierCurve>(basis).IsNull() ||
      !occ::down_cast<Geom_Conic>(basis).IsNull()) {
    spline = GeomConvert::CurveToBSplineCurve(piece);
  } else {
    GeomConvert_ApproxCurve approximation(piece, kTolerance, GeomAbs_C2, 200, 9);
    // A result that misses its tolerance is one too (mitcad#7052).
    if (approximation.HasResult() && approximation.MaxError() <= 10.0 * kTolerance) {
      spline = approximation.Curve();
    }
  }
  if (spline.IsNull()) {
    throw std::invalid_argument(kCannot);
  }
  return spline_segment(frame, spline);
}

// A set of three or more circular holes can be silently lost or returned
// as disconnected arcs by a simultaneous planar wire offset. Construct
// the real native union of the grown disks instead. Match each exposed
// circle/arc to its original support (not to a nearest edge or name guess).
// The earlier offset_area checks still control outer reach/split/refusal.
std::vector<Loop> round_hole_union(const Frame& frame, const Region& region, double distance) {
  std::vector<Segment> circles;
  for (std::size_t i = 1; i < region.loops.size(); ++i) {
    Segment circle = region.loops[i].segments.front();
    circle.radius -= distance;
    circles.push_back(std::move(circle));
  }
  const double tol = Precision::Confusion();
  bool overlap = false;
  for (std::size_t i = 0; i < circles.size(); ++i) {
    for (std::size_t j = i + 1; j < circles.size(); ++j) {
      const double separation = circles[i].center.Distance(circles[j].center);
      const double gap = separation - circles[i].radius - circles[j].radius;
      overlap = overlap || gap < -tol;
      if (std::abs(gap) <= tol) {
        throw std::invalid_argument("the inward profile offset makes two round holes touch at a point: "
                                    "use a smaller or larger offset");
      }
    }
  }
  if (!overlap) {
    std::vector<Loop> separated;
    for (const Segment& circle : circles) separated.push_back(Loop{{circle}});
    return separated;
  }
  TopoDS_Shape united;
  for (const Segment& circle : circles) {
    throw_if_cancelled();
    Region disk;
    disk.loops.push_back(Loop{{circle}});
    const ProfileFace face = make_profile(frame, disk, tol);
    if (united.IsNull()) {
      united = face.face;
      continue;
    }
    BRepAlgoAPI_Fuse fuse;
    NCollection_List<TopoDS_Shape> arguments, tools;
    arguments.Append(united);
    tools.Append(face.face);
    fuse.SetArguments(arguments);
    fuse.SetTools(tools);
    fuse.SetNonDestructive(true);
    fuse.Build();
    if (!fuse.IsDone() || fuse.HasErrors()) {
      throw std::invalid_argument(kCannot);
    }
    fuse.SimplifyResult(true, true);
    united = fuse.Shape();
    if (united.IsNull() || !BRepCheck_Analyzer(united, true, true).IsValid()) {
      throw std::invalid_argument(kCannot);
    }
  }
  std::vector<Loop> loops;
  for (TopExp_Explorer f(united, TopAbs_FACE); f.More(); f.Next()) {
    const TopoDS_Face face = TopoDS::Face(f.Current());
    const TopoDS_Wire outer = BRepTools::OuterWire(face);
    if (outer.IsNull()) {
      throw std::invalid_argument(kCannot);
    }
    for (TopExp_Explorer w(face, TopAbs_WIRE); w.More(); w.Next()) {
      if (!w.Current().IsSame(outer)) {
        // A ring of merged voids encloses a disconnected island of material.
        // It is not another hole to subtract from the main sketch region.
        throw std::invalid_argument(kSplit);
      }
    }
    Loop loop;
    for (BRepTools_WireExplorer e(outer); e.More(); e.Next()) {
      Segment s = edge_segment(frame, e.Current());
      if (s.kind != SegmentKind::Circle && s.kind != SegmentKind::Arc) {
        throw std::invalid_argument(kCannot);
      }
      const Segment* source = nullptr;
      for (const Segment& circle : circles) {
        if (s.center.Distance(circle.center) <= tol &&
            std::abs(s.radius - circle.radius) <= tol) {
          if (source) {
            throw std::invalid_argument(kCannot);
          }
          source = &circle;
        }
      }
      if (!source) {
        throw std::invalid_argument(kCannot);
      }
      s.name = source->name;
      loop.segments.push_back(std::move(s));
    }
    if (loop.segments.empty()) {
      throw std::invalid_argument(kCannot);
    }
    loops.push_back(std::move(loop));
  }
  if (loops.empty()) {
    throw std::invalid_argument(kCannot);
  }
  return loops;
}

// One region offset (see offset_regions).
Region offset_region(const Frame& frame, const Region& region, double distance) {
  const ProfileFace profile = make_profile(frame, region);
  // The segment name of each edge of the face.
  ShapeMap named;
  std::vector<std::string> names;
  for (const auto& [edge, name] : profile.edges) {
    if (named.FindIndex(edge) == 0) {
      named.Add(edge);
      names.push_back(name);
    }
  }
  const detail::OffsetArea area = detail::offset_area(profile.face, distance, kSplit, "profile");
  // The face edge an offset edge comes from, if any.
  const auto source_of = [&](const TopoDS_Shape& edge) -> std::optional<TopoDS_Shape> {
    const int index = area.offset_edges.FindIndex(edge);
    if (index <= 0) {
      return std::nullopt;
    }
    return area.origin[static_cast<std::size_t>(index - 1)];
  };
  // Each outline as a loop of segments in order around it, each named
  // after the segment its edge comes from; an edge the offset made of no
  // edge of the face (none is expected) after the one before it.
  const auto loop_of = [&](const TopoDS_Wire& wire) {
    Loop loop;
    std::vector<bool> unnamed;
    for (BRepTools_WireExplorer e(wire); e.More(); e.Next()) {
      Segment segment = edge_segment(frame, e.Current());
      const auto source = source_of(e.Current());
      const int index = source ? named.FindIndex(*source) : 0;
      unnamed.push_back(index <= 0);
      if (index > 0) {
        segment.name = names[static_cast<std::size_t>(index - 1)];
      }
      loop.segments.push_back(std::move(segment));
    }
    const std::size_t count = loop.segments.size();
    for (std::size_t pass = 0; pass < 2; ++pass) {
      for (std::size_t i = 0; i < count; ++i) {
        const std::size_t before = (i + count - 1) % count;
        if (unnamed[i] && !unnamed[before]) {
          loop.segments[i].name = loop.segments[before].name;
          unnamed[i] = false;
        }
      }
    }
    for (const bool missing : unnamed) {
      if (missing) {
        throw std::invalid_argument(kCannot);
      }
    }
    return loop;
  };
  Region result;
  result.name = region.name;
  result.loops.push_back(loop_of(area.outer));
  // Two circular holes grown inwards can be silently discarded by OCCT
  // as they approach one another, or returned as disconnected arcs after
  // overlap. Their exact planar union is known, so retain the two source
  // circles or construct the two exposed arcs instead. Keep the existing
  // outer-boundary/reach checks above and validate the reconstructed face.
  if (distance < 0.0 && region.loops.size() == 3 &&
      region.loops[1].segments.size() == 1 && region.loops[2].segments.size() == 1 &&
      region.loops[1].segments.front().kind == SegmentKind::Circle &&
      region.loops[2].segments.front().kind == SegmentKind::Circle) {
    Segment a = region.loops[1].segments.front();
    Segment b = region.loops[2].segments.front();
    a.radius -= distance;
    b.radius -= distance;
    const double dx = b.center.X() - a.center.X();
    const double dy = b.center.Y() - a.center.Y();
    const double separation = std::hypot(dx, dy);
    const double gap = separation - a.radius - b.radius;
    if (std::abs(gap) <= Precision::Confusion()) {
      throw std::invalid_argument("the inward profile offset makes two round holes touch at a point: "
                                  "use a smaller or larger offset");
    }
    if (gap > 0.0) {
      result.loops.push_back(Loop{{a}});
      result.loops.push_back(Loop{{b}});
    } else {
      // Both circles grow by the same amount; initially disjoint holes
      // cannot contain one another. The two outside arcs meet at the
      // exact intersection points, with no approximation or new names.
      const double theta = std::atan2(dy, dx);
      const double alpha = std::acos(std::clamp(
          (separation * separation + a.radius * a.radius - b.radius * b.radius) /
              (2.0 * separation * a.radius), -1.0, 1.0));
      const double beta = std::acos(std::clamp(
          (separation * separation + b.radius * b.radius - a.radius * a.radius) /
              (2.0 * separation * b.radius), -1.0, 1.0));
      a.kind = b.kind = SegmentKind::Arc;
      a.start_angle = theta + alpha;
      a.end_angle = theta - alpha + kTwoPi;
      const double other = theta + kTwoPi / 2.0;
      b.start_angle = other + beta;
      b.end_angle = other - beta + kTwoPi;
      result.loops.push_back(Loop{{a, b}});
    }
    // Refuse any invalid profile rather than return geometry that the
    // next Extrude cannot consume (including an external boundary touch).
    const ProfileFace checked = make_profile(frame, result, Precision::Confusion());
    if (checked.pinched) {
      throw std::invalid_argument(reach_message("profile", std::nullopt));
    }
    return result;
  }
  if (distance < 0.0 && region.loops.size() >= 4 &&
      std::all_of(region.loops.begin() + 1, region.loops.end(), [](const Loop& loop) {
        return loop.segments.size() == 1 && loop.segments.front().kind == SegmentKind::Circle;
      })) {
    for (Loop& loop : round_hole_union(frame, region, distance)) {
      result.loops.push_back(std::move(loop));
    }
    const ProfileFace checked = make_profile(frame, result, Precision::Confusion());
    if (checked.pinched) {
      throw std::invalid_argument(reach_message("profile", std::nullopt));
    }
    if (!BRepCheck_Analyzer(checked.face, true, true).IsValid()) {
      throw std::invalid_argument(kCannot);
    }
    return result;
  }
  for (const TopoDS_Wire& hole : area.holes) {
    result.loops.push_back(loop_of(hole));
  }
  return result;
}

} // namespace

namespace detail {

OffsetArea offset_area(const TopoDS_Face& face, double distance, const char* split, const char* area_word) {
  std::vector<TopoDS_Wire> loops{BRepTools::OuterWire(face)};
  for (TopExp_Explorer w(face, TopAbs_WIRE); w.More(); w.Next()) {
    if (!w.Current().IsSame(loops.front())) {
      loops.push_back(TopoDS::Wire(w.Current()));
    }
  }
  // The loop each edge of the face lies on.
  ShapeMap loop_edges;
  std::vector<int> edge_loop;
  for (std::size_t i = 0; i < loops.size(); ++i) {
    for (TopExp_Explorer e(loops[i], TopAbs_EDGE); e.More(); e.Next()) {
      if (loop_edges.FindIndex(e.Current()) == 0) {
        loop_edges.Add(e.Current());
        edge_loop.push_back(static_cast<int>(i));
      }
    }
  }
  // The loops of the face an outline's offset edges come from (0: the
  // outer one), given the offset's maps.
  const auto loops_of = [&](const TopoDS_Wire& outline, const ShapeMap& offset_edges,
                            const std::vector<TopoDS_Shape>& origin) {
    std::set<int> from;
    for (TopExp_Explorer e(outline, TopAbs_EDGE); e.More(); e.Next()) {
      const int offset = offset_edges.FindIndex(e.Current());
      if (offset <= 0) {
        continue;
      }
      const int index = loop_edges.FindIndex(origin[static_cast<std::size_t>(offset - 1)]);
      if (index > 0) {
        from.insert(edge_loop[static_cast<std::size_t>(index - 1)]);
      }
    }
    return from;
  };
  // Whether an inward offset's outlines show a hole grown into the outline
  // (mitcad#4079): one outline made of edges of the outer loop and of a
  // hole (the hole opened into the outline), or a hole's outline touching
  // an outline of the outer loop.
  const auto reaches = [&](const std::vector<std::pair<int, TopoDS_Wire>>& outlines, const ShapeMap& offset_edges,
                           const std::vector<TopoDS_Shape>& origin) {
    std::vector<TopoDS_Wire> outer_outlines;
    std::vector<TopoDS_Wire> hole_outlines;
    for (const auto& outline : outlines) {
      const std::set<int> from = loops_of(outline.second, offset_edges, origin);
      if (from.count(0) == 0) {
        hole_outlines.push_back(outline.second);
      } else if (from.size() > 1) {
        return true;
      } else {
        outer_outlines.push_back(outline.second);
      }
    }
    for (const TopoDS_Wire& outer : outer_outlines) {
      for (const TopoDS_Wire& hole : hole_outlines) {
        const std::optional<double> gap = gap_between(outer, hole);
        if (gap && *gap <= Precision::Confusion()) {
          return true;
        }
      }
    }
    return false;
  };
  const bool grows_holes = distance < 0.0 && loops.size() > 1;
  // The outlines of one loop of the face offset on its own by the inward
  // `depth` (the outer loop closing in, a hole growing: offset as the area
  // inside it, its wire turned round, by -depth), none when OCCT cannot
  // offset it. An empty copy of the face takes the loop back as the face
  // runs it. Apart from the other loops, OCCT never offsets loops that
  // nearly touch each other.
  const auto alone = [&](std::size_t i, double depth) {
    TopoDS_Face piece = TopoDS::Face(face.EmptyCopied());
    BRep_Builder().Add(piece, i == 0 ? loops[i] : TopoDS::Wire(loops[i].Reversed()));
    std::vector<TopoDS_Wire> result;
    try {
      ShapeMap offset_edges;
      std::vector<TopoDS_Shape> origin;
      for (const auto& outline : offset_outlines(piece, {loops[i]}, i == 0 ? -depth : depth, offset_edges, origin)) {
        result.push_back(outline.second);
      }
    } catch (const Cancelled&) {
      throw;
    } catch (const std::runtime_error&) {
      result.clear();
    } catch (const Standard_Failure&) {
      result.clear();
    }
    return result;
  };
  // A hole the inward offset grows meets the outline when the offset is
  // half the gap between them, or sooner where a sharp corner of the
  // offset outlines reaches across it first (mitcad#4079). At half the gap
  // or more the offset is refused before it is made. The size it names is
  // half the gap when, a thousandth short of it, each hole's outline and the
  // outline's, offset each on its own, are still as far apart as the gap
  // less twice that offset (to a hundredth of that rest): both closed in at
  // the offset's rate, no corner reaching across sooner.
  if (grows_holes) {
    std::optional<double> gap;
    for (std::size_t i = 1; i < loops.size(); ++i) {
      const std::optional<double> hole_gap = gap_between(loops.front(), loops[i]);
      if (hole_gap && (!gap || *hole_gap < *gap)) {
        gap = hole_gap;
      }
    }
    if (gap && -2.0 * distance >= *gap - Precision::Confusion()) {
      // An offset that leaves nothing of the outline itself is refused as
      // that, as it was before.
      if (alone(0, -distance).empty()) {
        throw std::invalid_argument(kNothingLeft);
      }
      const double from = *gap / 2.0;
      std::optional<double> known;
      if (from > Precision::Confusion()) {
        const double short_of = from * (1.0 - 1.0e-3);
        const double rest = *gap - 2.0 * short_of;
        const std::vector<TopoDS_Wire> outline = alone(0, short_of);
        bool apart = !outline.empty();
        for (std::size_t i = 1; apart && i < loops.size(); ++i) {
          const std::vector<TopoDS_Wire> hole = alone(i, short_of);
          apart = !hole.empty();
          for (const TopoDS_Wire& a : outline) {
            for (const TopoDS_Wire& b : hole) {
              const std::optional<double> between = gap_between(a, b);
              apart = apart && between && *between >= 0.99 * rest;
            }
          }
        }
        if (apart) {
          known = from;
        }
      }
      throw std::invalid_argument(reach_message(area_word, known));
    }
  }
  OffsetArea area;
  std::vector<std::pair<int, TopoDS_Wire>> outlines;
  try {
    outlines = offset_outlines(face, loops, distance, area.offset_edges, area.origin);
  } catch (const Cancelled&) {
    throw;
  } catch (const std::runtime_error&) {
    throw std::invalid_argument(distance < 0.0 ? kNothingLeft : kCannot);
  } catch (const Standard_Failure&) {
    throw std::invalid_argument(distance < 0.0 ? kNothingLeft : kCannot);
  }
  // A hole a sharp corner grew into the outline before half the gap: the
  // size where that starts is not told.
  if (grows_holes && reaches(outlines, area.offset_edges, area.origin)) {
    throw std::invalid_argument(reach_message(area_word, std::nullopt));
  }
  // An outline with an edge of the outer loop is the outer one; holes that
  // run into each other as the inward offset grows them become one hole.
  std::vector<TopoDS_Wire> outer;
  for (const auto& outline : outlines) {
    const std::set<int> from = loops_of(outline.second, area.offset_edges, area.origin);
    if (from.count(0) > 0) {
      outer.push_back(outline.second);
    } else {
      area.holes.push_back(outline.second);
    }
  }
  if (outer.empty()) {
    throw std::invalid_argument(distance < 0.0 ? kNothingLeft : kCannot);
  }
  if (outer.size() > 1) {
    throw std::invalid_argument(split);
  }
  area.outer = outer.front();
  return area;
}

} // namespace detail

std::vector<Region> offset_regions(const Frame& frame, const std::vector<Region>& regions, double distance) {
  if (!std::isfinite(distance)) {
    throw std::invalid_argument("the profile offset is not a number");
  }
  if (distance == 0.0) {
    return regions;
  }
  // An operation of its own (mitcad#4364): a crash inside OCCT's offset is
  // the profile offset's error, as a Standard_Failure is, and MitCad goes
  // on; the worded refusals (std::invalid_argument) pass through as they
  // are.
  return detail::run("profile offset", [&] {
    std::vector<Region> result;
    result.reserve(regions.size());
    for (const Region& region : regions) {
      throw_if_cancelled();
      result.push_back(offset_region(frame, region, distance));
    }
    return result;
  });
}

} // namespace mitcad::geometry
