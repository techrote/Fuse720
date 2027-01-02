// SPDX-License-Identifier: MIT
// Holes: types, drill points, extents, several positions and names. Volumes
// follow the T0 models (hole_*).

#include <cmath>
#include <optional>
#include <string>

#include <BRepAlgoAPI_Common.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRep_Builder.hxx>
#include <ShapeBuild_ReShape.hxx>
#include <ShapeUpgrade_ShapeDivideClosedEdges.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include "check.hpp"
#include "mitcad/geometry/boolean.hpp"
#include "mitcad/geometry/datum.hpp"
#include "mitcad/geometry/edge_continuity.hpp"
#include "mitcad/geometry/dressup.hpp"
#include "mitcad/geometry/faceops.hpp"
#include "mitcad/geometry/hole.hpp"
#include "mitcad/geometry/persist.hpp"
#include "mitcad/geometry/query.hpp"
#include "mitcad/geometry/reference.hpp"

namespace test {
namespace {

using namespace mitcad::geometry;

constexpr double kDegree = kPi / 180.0;

// The 60 x 40 x 20 block of the T0 hole models.
ShapePtr block() { return extrude("F2", {rectangle(1, 0, 0, 60, 40)}, 0, 20); }

// A hole at (30, 20) on the block's top, pointing down.
HoleSpec at_top(double diameter) {
  HoleSpec spec;
  spec.feature = "F3";
  spec.positions = {gp_Ax1(gp_Pnt(30, 20, 20), gp_Dir(0, 0, -1))};
  spec.diameter = diameter;
  return spec;
}

double cut_volume(const ShapePtr& body, const HoleSpec& spec) {
  const BooleanResult cut = boolean(BooleanOp::Cut, {body.get()}, *hole_tool(spec));
  return cut.pieces.size() == 1 ? volume(*cut.pieces.front().shape) : -1.0;
}

void test_blind_holes() {
  // hole_simple_distance: 10 mm, 10 deep to the shoulder, 118 degree point.
  HoleSpec spec = at_top(10);
  spec.depth = 10;
  const ShapePtr tool = hole_tool(spec);
  const double point = 5 / std::tan(59 * kDegree);
  CHECK(near(volume(*tool), kPi * 25 * 10 + kPi * 25 * point / 3));
  CHECK(faces_named(*tool, "F3:hole0.wall") == 1 && faces_named(*tool, "F3:hole0.tip") == 1);
  CHECK(faces_named(*tool, "F3:hole0.top") == 1 && tool->face_count() == 3);
  const ShapePtr body = block();
  const BooleanResult cut = boolean(BooleanOp::Cut, {body.get()}, *tool);
  CHECK(cut.pieces.size() == 1);
  if (cut.pieces.size() == 1) {
    const Shape& drilled = *cut.pieces.front().shape;
    CHECK(near(volume(drilled), 47135.95, 1e-6));
    CHECK(faces_named(drilled, "F3:hole0.wall") == 1 && faces_named(drilled, "F3:hole0.tip") == 1);
    CHECK(drilled.find_faces("F3:hole0.top").empty());
    CHECK(drilled.find_edges(edge("F3:hole0.tip", "F3:hole0.wall")).size() == 1);
    CHECK(edge_names_unique(drilled));
  }
  // hole_tip_90 and a flat bottom.
  spec.tip_angle = 90 * kDegree;
  CHECK(near(cut_volume(body, spec), 48000 - kPi * 25 * 10 - kPi * 25 * 5 / 3));
  spec.flat = true;
  CHECK(near(cut_volume(body, spec), 48000 - kPi * 25 * 10));
}

void test_through_and_types() {
  const ShapePtr body = block();
  // hole_through_simple: 6.6 mm through all.
  HoleSpec spec = at_top(6.6);
  spec.extent = HoleExtent::ThroughAll;
  spec.bodies = {body};
  CHECK(near(cut_volume(body, spec), 48000 - kPi * 3.3 * 3.3 * 20));
  // hole_counterbore: 11 mm, 6.4 deep.
  spec.type = HoleType::Counterbore;
  spec.counterbore_diameter = 11;
  spec.counterbore_depth = 6.4;
  CHECK(near(cut_volume(body, spec), 48000 - kPi * (3.3 * 3.3 * (20 - 6.4) + 5.5 * 5.5 * 6.4)));
  CHECK(faces_named(*hole_tool(spec), "F3:hole0.cbore_floor") == 1);
  spec.counterbore_diameter = 6;
  CHECK(throws_with([&] { hole_tool(spec); }, "wider than the hole"));
  // hole_countersink: 12 mm at 90 degrees, a cone 2.7 deep.
  spec.type = HoleType::Countersink;
  spec.countersink_diameter = 12;
  spec.countersink_angle = 90 * kDegree;
  CHECK(near(cut_volume(body, spec),
             48000 - kPi * 3.3 * 3.3 * (20 - 2.7) - kPi * 2.7 / 3 * (36 + 6 * 3.3 + 3.3 * 3.3)));
  CHECK(faces_named(*hole_tool(spec), "F3:hole0.csink") == 1);
  // Nothing to drill through.
  spec.bodies.clear();
  CHECK(throws_with([&] { hole_tool(spec); }, "no body to drill through"));
}

void test_targets_and_positions() {
  const ShapePtr body = block();
  // hole_to_object: 8 mm down to a plane 5 mm above the bottom; the point
  // goes past it.
  HoleSpec spec = at_top(8);
  spec.extent = HoleExtent::Target;
  Target plane;
  plane.plane = gp_Pln(gp_Pnt(0, 0, 5), gp_Dir(0, 0, 1));
  spec.target = plane;
  const double point = 4 / std::tan(59 * kDegree);
  CHECK(near(cut_volume(body, spec), 48000 - kPi * 16 * 15 - kPi * 16 * point / 3));
  // To the body: its far face from the top, here the bottom.
  Target to_body;
  to_body.kind = Target::Kind::Body;
  to_body.body = body;
  spec.target = to_body;
  spec.flat = true;
  CHECK(near(cut_volume(body, spec), 48000 - kPi * 16 * 20));
  // A plane above the start is not reached.
  spec.target = plane;
  spec.target->plane = gp_Pln(gp_Pnt(0, 0, 30), gp_Dir(0, 0, 1));
  CHECK(throws_with([&] { hole_tool(spec); }, "behind the start"));

  // hole_sketch_points: four 5 mm holes through a 10 mm plate.
  const ShapePtr plate = extrude("F2", {rectangle(1, 0, 0, 60, 40)}, 0, 10);
  HoleSpec four = at_top(5);
  four.positions.clear();
  const double corners[4][2] = {{10, 10}, {50, 10}, {50, 30}, {10, 30}};
  for (const auto& corner : corners) {
    four.positions.emplace_back(gp_Pnt(corner[0], corner[1], 10), gp_Dir(0, 0, -1));
  }
  four.extent = HoleExtent::ThroughAll;
  four.bodies = {plate};
  CHECK(near(cut_volume(plate, four), 60 * 40 * 10 - 4 * kPi * 2.5 * 2.5 * 10));
  const ShapePtr tools = hole_tool(four);
  CHECK(faces_named(*tools, "F3:hole3.wall") == 1 && solids(*tools).size() == 4);
}

// Twice the distance from the axis of the hole at (30, 20) to the body it
// drilled: the diameter its flats or crush ribs' tips touch (mitcad#1517).
// The axis is taken from 1 to 5 mm below the top, farther from the hole's
// rim and from a 10 mm deep hole's bottom than from its sides.
double inner_diameter(const ShapePtr& body, const HoleSpec& spec) {
  const BooleanResult cut = boolean(BooleanOp::Cut, {body.get()}, *hole_tool(spec));
  if (cut.pieces.size() != 1) {
    return -1.0;
  }
  const TopoDS_Edge axis = BRepBuilderAPI_MakeEdge(gp_Pnt(30, 20, 19), gp_Pnt(30, 20, 15)).Edge();
  BRepExtrema_DistShapeShape distance(axis, cut.pieces.front().shape->occt());
  return distance.IsDone() ? 2.0 * distance.Value() : -1.0;
}

void test_press_fits() {
  const ShapePtr body = block();
  // A 5 mm pin in a hex hole whose flats lie 0.2 mm under it, through the
  // block.
  HoleSpec spec = at_top(5);
  spec.extent = HoleExtent::ThroughAll;
  spec.bodies = {body};
  spec.press_fit = PressFit::Polygon;
  spec.press_fit_count = 6;
  spec.press_fit_inner = 4.8;
  const ShapePtr hex = hole_tool(spec);
  for (int k = 0; k < 6; ++k) {
    CHECK(faces_named(*hex, "F3:hole0.flat" + std::to_string(k)) == 1);
  }
  CHECK(faces_named(*hex, "F3:hole0.top") == 1 && faces_named(*hex, "F3:hole0.tip") == 1);
  CHECK(hex->face_count() == 8);
  CHECK(near(cut_volume(body, spec), 48000 - std::sqrt(3.0) / 2.0 * 4.8 * 4.8 * 20));
  CHECK(near(inner_diameter(body, spec), 4.8));
  // A square turned 45 degrees, 10 deep with a flat bottom (no drill
  // point).
  spec.press_fit_count = 4;
  spec.press_fit_angle = 45 * kDegree;
  spec.extent = HoleExtent::Distance;
  spec.depth = 10;
  CHECK(faces_named(*hole_tool(spec), "F3:hole0.flat3") == 1);
  CHECK(near(cut_volume(body, spec), 48000 - 4.8 * 4.8 * 10));
  CHECK(near(inner_diameter(body, spec), 4.8));

  // An 8 mm pin in three crush ribs: tips 0.2 mm under it, 0.3 mm high, so
  // the bore is 8.4 mm.
  HoleSpec ribs = at_top(8);
  ribs.extent = HoleExtent::ThroughAll;
  ribs.bodies = {body};
  ribs.press_fit = PressFit::CrushRibs;
  ribs.press_fit_count = 3;
  ribs.press_fit_inner = 7.8;
  ribs.press_fit_bore = 8.4;
  const ShapePtr ribbed = hole_tool(ribs);
  for (int k = 0; k < 3; ++k) {
    const std::string rib = "F3:hole0.rib" + std::to_string(k);
    CHECK(faces_named(*ribbed, rib + ".side0") == 1 && faces_named(*ribbed, rib + ".side1") == 1);
    CHECK(faces_named(*ribbed, "F3:hole0.wall" + std::to_string(k)) == 1);
  }
  CHECK(ribbed->face_count() == 11);
  // Each rib is the bore's sector over its base less the two triangles
  // from the axis to its flanks.
  const double r = 4.2;
  const double half = std::asin(0.3 / r);
  const double rib_area = r * r * half - 3.9 * r * std::sin(half);
  CHECK(near(cut_volume(body, ribs), 48000 - (kPi * r * r - 3 * rib_area) * 20));
  CHECK(near(inner_diameter(body, ribs), 7.8));
  // Ribs that do not fit, and a bore no wider than the tips.
  ribs.press_fit_count = 50;
  CHECK(throws_with([&] { hole_tool(ribs); }, "do not fit round the bore"));
  ribs.press_fit_count = 3;
  ribs.press_fit_bore = 7.8;
  CHECK(throws_with([&] { hole_tool(ribs); }, "bore must be wider"));
}

// A 6 mm hole lying on the bed (mitcad#1515): into the block's side at
// (30, 0, 10) along +y, its roof up +z.
HoleSpec lying(double depth) {
  HoleSpec spec;
  spec.feature = "F3";
  spec.positions = {gp_Ax1(gp_Pnt(30, 0, 10), gp_Dir(0, 1, 0))};
  spec.diameter = 6;
  spec.depth = depth;
  spec.roofs = {gp_Dir(0, 0, 1)};
  return spec;
}

// A teardrop's section of the radius r: the circle's lower three quarters
// and the square of side r between the axis, the sides' feet and the point.
double teardrop_area(double r) { return 0.75 * kPi * r * r + r * r; }

void test_print_shapes() {
  const ShapePtr body = block();
  // A teardrop through the block: 40 mm of its section; the lower arc keeps
  // the diameter, which the tangent sides keep too.
  HoleSpec spec = lying(0);
  spec.extent = HoleExtent::ThroughAll;
  spec.bodies = {body};
  const ShapePtr tool = hole_tool(spec);
  CHECK(faces_named(*tool, "F3:hole0.roof0") == 1 && faces_named(*tool, "F3:hole0.roof1") == 1);
  CHECK(faces_named(*tool, "F3:hole0.wall") == 1 && faces_named(*tool, "F3:hole0.top") == 1);
  CHECK(faces_named(*tool, "F3:hole0.roof") == 0);
  CHECK_NEAR(cut_volume(body, spec), 48000 - teardrop_area(3) * 40);
  const BooleanResult cut = boolean(BooleanOp::Cut, {body.get()}, *tool);
  CHECK(cut.pieces.size() == 1);
  if (cut.pieces.size() == 1) {
    const Shape& drilled = *cut.pieces.front().shape;
    CHECK(faces_named(drilled, "F3:hole0.roof0") == 1 && faces_named(drilled, "F3:hole0.roof1") == 1);
    CHECK(faces_named(drilled, "F3:hole0.wall") == 1);
    CHECK(edge_names_unique(drilled));
    const TopoDS_Edge axis = BRepBuilderAPI_MakeEdge(gp_Pnt(30, 5, 10), gp_Pnt(30, 35, 10)).Edge();
    BRepExtrema_DistShapeShape distance(axis, drilled.occt());
    CHECK(distance.IsDone() && near(distance.Value(), 3.0));
  }

  // A flat roof 0.4 mm above the circle cuts the point's top off: a
  // triangle as high as the point stands above the roof, twice as wide.
  spec.roof_sag = 0.4;
  const ShapePtr flat = hole_tool(spec);
  CHECK(faces_named(*flat, "F3:hole0.roof") == 1 && faces_named(*flat, "F3:hole0.roof0") == 1);
  const double above = 3 * std::sqrt(2.0) - 3.4;
  CHECK_NEAR(cut_volume(body, spec), 48000 - (teardrop_area(3) - above * above) * 40);
  // A roof above the point leaves the point.
  spec.roof_sag = 2;
  CHECK(faces_named(*hole_tool(spec), "F3:hole0.roof") == 0);
  CHECK_NEAR(cut_volume(body, spec), 48000 - teardrop_area(3) * 40);

  // Blind, 15 deep: the drill point beyond the roof's end; flat, the end
  // is the bottom too.
  HoleSpec blind = lying(15);
  const double point = 3 / std::tan(59 * kDegree);
  const ShapePtr pointed = hole_tool(blind);
  CHECK(faces_named(*pointed, "F3:hole0.tip") == 1 && faces_named(*pointed, "F3:hole0.roof_end") == 1);
  CHECK_NEAR(volume(*pointed), teardrop_area(3) * 15 + kPi * 9 * point / 3);
  blind.flat = true;
  const ShapePtr bottomed = hole_tool(blind);
  CHECK(faces_named(*bottomed, "F3:hole0.tip") == 1 && faces_named(*bottomed, "F3:hole0.roof_end") == 1);
  CHECK(bottomed->find_faces("F3:hole0.tip") == bottomed->find_faces("F3:hole0.roof_end"));
  CHECK_NEAR(volume(*bottomed), teardrop_area(3) * 15);

  // A counterbore 11 wide, 6.4 deep gets its own roof; the hole's lies
  // inside it there.
  blind.type = HoleType::Counterbore;
  blind.counterbore_diameter = 11;
  blind.counterbore_depth = 6.4;
  const ShapePtr bored = hole_tool(blind);
  CHECK(faces_named(*bored, "F3:hole0.cbore_roof0") == 1 && faces_named(*bored, "F3:hole0.cbore_roof1") == 1);
  CHECK(faces_named(*bored, "F3:hole0.cbore_wall") == 1 && faces_named(*bored, "F3:hole0.cbore_floor") == 1);
  CHECK_NEAR(volume(*bored), teardrop_area(5.5) * 6.4 + teardrop_area(3) * (15 - 6.4));
  CHECK(cut_volume(body, blind) > 0);

  // A hole with no roof stays round.
  HoleSpec plain = lying(15);
  plain.flat = true;
  plain.roofs = {std::nullopt};
  CHECK_NEAR(volume(*hole_tool(plain)), kPi * 9 * 15);
  CHECK(faces_named(*hole_tool(plain), "F3:hole0.roof0") == 0);

  // A roof along the axis, a roof for only some holes, a taper.
  HoleSpec wrong = lying(15);
  wrong.roofs = {gp_Dir(0, 1, 0)};
  CHECK(throws_with([&] { hole_tool(wrong); }, "right angles to the hole's axis"));
  wrong.roofs = {gp_Dir(0, 0, 1), gp_Dir(0, 0, 1)};
  CHECK(throws_with([&] { hole_tool(wrong); }, "every hole"));
  wrong.roofs = {gp_Dir(0, 0, 1)};
  wrong.taper = 5 * kDegree;
  CHECK(throws_with([&] { hole_tool(wrong); }, "no print shape"));
}

// An M3 nut pocket (mitcad#1518): an ISO 4032 nut, 5.5 across the flats and
// 2.4 high, with 0.3 mm of clearance, about a 3.4 mm clearance hole through
// the block from its top.
HoleSpec nut_pocket() {
  HoleSpec spec = at_top(3.4);
  spec.type = HoleType::NutPocket;
  spec.extent = HoleExtent::ThroughAll;
  spec.pocket_across_flats = 5.8;
  spec.pocket_depth = 2.7;
  return spec;
}

void test_nut_pockets() {
  const ShapePtr body = block();
  const double hexagon = std::sqrt(3.0) / 2.0 * 5.8 * 5.8;
  const double bore = kPi * 1.7 * 1.7 * (20 - 2.7);
  HoleSpec spec = nut_pocket();
  spec.bodies = {body};
  const ShapePtr tool = hole_tool(spec);
  for (int k = 0; k < 6; ++k) {
    CHECK(faces_named(*tool, "F3:hole0.pocket" + std::to_string(k)) == 1);
  }
  CHECK(faces_named(*tool, "F3:hole0.pocket_floor") == 1 && faces_named(*tool, "F3:hole0.top") == 1);
  CHECK(faces_named(*tool, "F3:hole0.wall") == 1 && faces_named(*tool, "F3:hole0.pocket_roof") == 0);
  CHECK_NEAR(cut_volume(body, spec), 48000 - hexagon * 2.7 - bore);
  const BooleanResult cut = boolean(BooleanOp::Cut, {body.get()}, *tool);
  CHECK(cut.pieces.size() == 1);
  if (cut.pieces.size() == 1) {
    const Shape& drilled = *cut.pieces.front().shape;
    CHECK(faces_named(drilled, "F3:hole0.pocket0") == 1 && faces_named(drilled, "F3:hole0.pocket_floor") == 1);
    CHECK(edge_names_unique(drilled));
  }

  // A side slot along the first flat (its normal +x, the slot towards -y
  // from the axis at y = 20) out past the block's side: half the hexagon and
  // the slot 5.8 wide, 20 long inside the block.
  spec.pocket_slot = 25;
  const ShapePtr slotted = hole_tool(spec);
  CHECK(faces_named(*slotted, "F3:hole0.slot_end") == 1);
  CHECK(faces_named(*slotted, "F3:hole0.pocket1") == 0 && faces_named(*slotted, "F3:hole0.pocket2") == 0);
  CHECK(faces_named(*slotted, "F3:hole0.pocket0") == 1 && faces_named(*slotted, "F3:hole0.pocket3") == 1);
  CHECK(faces_named(*slotted, "F3:hole0.pocket_floor") == 1);
  const double slotted_area = hexagon / 2.0 + 20 * 5.8;
  CHECK_NEAR(cut_volume(body, spec), 48000 - slotted_area * 2.7 - bore);

  // The same 5 mm below the top: a cavity with a roof the slot opens.
  spec.pocket_offset = 5;
  const ShapePtr buried = hole_tool(spec);
  CHECK(faces_named(*buried, "F3:hole0.pocket_roof") == 1 && faces_named(*buried, "F3:hole0.top") == 1);
  CHECK_NEAR(cut_volume(body, spec), 48000 - slotted_area * 2.7 - bore);

  // Two positions use the same oblique exit plane. The slots meet it at
  // different distances, and the pocket-only tools contain no bore.
  spec.positions.push_back(gp_Ax1(gp_Pnt(45, 10, 20), gp_Dir(0, 0, -1)));
  spec.pocket_slot.reset();
  spec.pocket_slot_ends = {{0, 20, 21}, {0, 10, 11}};
  spec.pocket_only = true;
  const ShapePtr to_face = hole_tool(spec);
  CHECK(faces_named(*to_face, "F3:hole0.wall") == 0 && faces_named(*to_face, "F3:hole1.wall") == 0);
  const gp_Pln first_exit = face_plane(*to_face, "F3:hole0.slot_end");
  const gp_Pln second_exit = face_plane(*to_face, "F3:hole1.slot_end");
  CHECK_NEAR(first_exit.Distance(gp_Pnt(30, 0, 15)), 0.0);
  CHECK_NEAR(second_exit.Distance(gp_Pnt(45, 0, 15)), 0.0);
  CHECK_NEAR(second_exit.Distance(gp_Pnt(45, -1, 12.3)), 0.0);

  // A pocket no wider than the hole, a slot inside it, a pocket as deep as
  // the hole.
  HoleSpec wrong = nut_pocket();
  wrong.bodies = {body};
  wrong.pocket_across_flats = 3.4;
  CHECK(throws_with([&] { hole_tool(wrong); }, "wider than the hole"));
  wrong = nut_pocket();
  wrong.bodies = {body};
  wrong.pocket_slot = 3;
  CHECK(throws_with([&] { hole_tool(wrong); }, "reach out of the pocket"));
  wrong = nut_pocket();
  wrong.extent = HoleExtent::Distance;
  wrong.depth = 2;
  CHECK(throws_with([&] { hole_tool(wrong); }, "shallower than the hole"));
}

// An M3 counterbore, 6.5 wide and 3.4 deep, about a 3.4 mm hole through the
// block from its bottom, opening toward the print bed (mitcad#1516).
HoleSpec from_bed() {
  HoleSpec spec;
  spec.feature = "F3";
  spec.positions = {gp_Ax1(gp_Pnt(30, 20, 0), gp_Dir(0, 0, 1))};
  spec.diameter = 3.4;
  spec.type = HoleType::Counterbore;
  spec.counterbore_diameter = 6.5;
  spec.counterbore_depth = 3.4;
  spec.extent = HoleExtent::ThroughAll;
  spec.bridged = {true};
  spec.bridge_layer = 0.2;
  return spec;
}

void test_print_bridging() {
  const ShapePtr body = block();
  const double counterbore = kPi * 3.25 * 3.25 * 3.4;
  const double bore = kPi * 1.7 * 1.7;
  // A sacrificial layer: the bore starts one layer above the floor.
  HoleSpec spec = from_bed();
  spec.bodies = {body};
  spec.bridging = Bridging::Sacrificial;
  const ShapePtr membrane = hole_tool(spec);
  CHECK(faces_named(*membrane, "F3:hole0.bridge0") == 1);
  CHECK_NEAR(cut_volume(body, spec), 48000 - counterbore - bore * (20 - 3.6));
  // Its thickness follows the layer height.
  spec.bridge_layer = 0.3;
  CHECK_NEAR(cut_volume(body, spec), 48000 - counterbore - bore * (20 - 3.7));

  // Stepped: the first layer opens a strip as wide as the hole across the
  // counterbore, the second the square of the hole's diameter.
  spec.bridging = Bridging::Stepped;
  spec.bridge_layer = 0.2;
  const ShapePtr steps = hole_tool(spec);
  // The square's top is four corners round the bore it touches, numbered;
  // the first step's top two pieces beside the square.
  for (int k = 0; k < 4; ++k) {
    CHECK(faces_named(*steps, "F3:hole0.bridge1#" + std::to_string(k)) == 1);
  }
  CHECK(faces_named(*steps, "F3:hole0.bridge0#0") == 1 && faces_named(*steps, "F3:hole0.bridge0#1") == 1);
  CHECK(faces_named(*steps, "F3:hole0.bridge0.side0") == 1 && faces_named(*steps, "F3:hole0.bridge0.side1") == 1);
  CHECK(faces_named(*steps, "F3:hole0.bridge1.side0") == 1 && faces_named(*steps, "F3:hole0.bridge1.side1") == 1);
  const double strip = 2 * (1.7 * std::sqrt(3.25 * 3.25 - 1.7 * 1.7) + 3.25 * 3.25 * std::asin(1.7 / 3.25));
  CHECK_NEAR(cut_volume(body, spec), 48000 - counterbore - strip * 0.2 - 3.4 * 3.4 * 0.2 - bore * (20 - 3.8));

  // A nut pocket at the start bridged the same way, and a hole not bridged.
  HoleSpec pocket = from_bed();
  pocket.bodies = {body};
  pocket.type = HoleType::NutPocket;
  pocket.pocket_across_flats = 5.8;
  pocket.pocket_depth = 2.7;
  pocket.bridging = Bridging::Sacrificial;
  const double hexagon = std::sqrt(3.0) / 2.0 * 5.8 * 5.8;
  CHECK_NEAR(cut_volume(body, pocket), 48000 - hexagon * 2.7 - bore * (20 - 2.9));
  pocket.bridged = {false};
  CHECK_NEAR(cut_volume(body, pocket), 48000 - hexagon * 2.7 - bore * (20 - 2.7));

  // Layers past the hole's depth, a countersink, a pocket with a slot.
  HoleSpec wrong = from_bed();
  wrong.bridging = Bridging::Stepped;
  wrong.extent = HoleExtent::Distance;
  wrong.depth = 3.6;
  CHECK(throws_with([&] { hole_tool(wrong); }, "end before the hole's depth"));
  wrong = from_bed();
  wrong.bodies = {body};
  wrong.bridging = Bridging::Sacrificial;
  wrong.type = HoleType::Countersink;
  wrong.countersink_diameter = 6.5;
  wrong.countersink_angle = 90 * kDegree;
  CHECK(throws_with([&] { hole_tool(wrong); }, "only a counterbore or a nut pocket"));
  wrong = from_bed();
  wrong.bridging = Bridging::Sacrificial;
  wrong.bridged = {true, true};
  CHECK(throws_with([&] { hole_tool(wrong); }, "for every hole"));
}

// A hole that ends on its target (mitcad#2834): down from the top to a
// plane tilted 10 degrees that the axis meets 5 mm above the bottom. Its
// end face lies on the plane (no wedge left under it), and the volume is
// the cylinder's to the axis' height, the plane rising as much on one side
// as it falls on the other.
void test_follow_target() {
  const ShapePtr body = block();
  HoleSpec spec = at_top(8);
  spec.extent = HoleExtent::Target;
  spec.follow_target = true;
  const gp_Dir tilted(std::sin(10 * kDegree), 0, std::cos(10 * kDegree));
  Target plane;
  plane.plane = gp_Pln(gp_Pnt(30, 20, 5), tilted);
  spec.target = plane;
  const ShapePtr tool = hole_tool(spec);
  CHECK(faces_named(*tool, "F3:hole0.tip") == 1 && faces_named(*tool, "F3:hole0.wall") == 1);
  CHECK(face_plane(*tool, "F3:hole0.tip").Axis().Direction().IsParallel(tilted, 1e-9));
  CHECK(near(cut_volume(body, spec), 48000 - kPi * 16 * 15));
  // A counterbore keeps its floor; the hole still ends on the plane.
  spec.type = HoleType::Counterbore;
  spec.counterbore_diameter = 12;
  spec.counterbore_depth = 4;
  CHECK(near(cut_volume(body, spec), 48000 - kPi * (16 * 11 + 36 * 4)));
  // Round and straight holes only, up to a plane or a planar face.
  HoleSpec wrong = spec;
  wrong.taper = 2 * kDegree;
  CHECK(throws_with([&] { hole_tool(wrong); }, "round and straight"));
  wrong = spec;
  Target to_body;
  to_body.kind = Target::Kind::Body;
  to_body.body = body;
  wrong.target = to_body;
  CHECK(throws_with([&] { hole_tool(wrong); }, "a plane or a planar face"));
}

// A hole To Next (mitcad#6526): down into a block with a bore of 8 mm across
// it at half its height, it ends in the bore and leaves the floor under it;
// through all it goes through the floor too. A second hole beside the bore
// meets no space and goes through the block.
void test_to_next() {
  const ShapePtr solid = block();
  HoleSpec across;
  across.feature = "F4";
  across.positions = {gp_Ax1(gp_Pnt(30, 0, 10), gp_Dir(0, 1, 0))};
  across.diameter = 8;
  across.extent = HoleExtent::ThroughAll;
  across.bodies = {solid};
  const BooleanResult bored = boolean(BooleanOp::Cut, {solid.get()}, *hole_tool(across));
  CHECK(bored.pieces.size() == 1);
  if (bored.pieces.size() != 1) {
    return;
  }
  const ShapePtr body = bored.pieces.front().shape;
  const double before = volume(*body);
  HoleSpec spec = at_top(4);
  spec.bodies = {body};
  spec.extent = HoleExtent::ToNext;
  // The block is the same above and below the bore: through all takes twice
  // what the hole takes above it.
  const double next = before - cut_volume(body, spec);
  spec.extent = HoleExtent::ThroughAll;
  const double all = before - cut_volume(body, spec);
  CHECK(near(all, 2 * next, 1e-6));
  // Longer than to where its axis meets the bore, shorter than to its middle.
  CHECK(next > kPi * 4 * 6 && next < kPi * 4 * 10);
  CHECK(near(volume(*body), before));
  spec.extent = HoleExtent::ToNext;
  spec.positions = {gp_Ax1(gp_Pnt(30, 20, 20), gp_Dir(0, 0, -1)), gp_Ax1(gp_Pnt(10, 20, 20), gp_Dir(0, 0, -1))};
  const ShapePtr tool = hole_tool(spec);
  CHECK(faces_named(*tool, "F3:hole0.wall") == 1 && faces_named(*tool, "F3:hole1.tip") == 1);
  CHECK(near(before - cut_volume(body, spec), next + kPi * 4 * 20, 1e-6));
  // Out of the block.
  spec.positions = {gp_Ax1(gp_Pnt(80, 20, 20), gp_Dir(0, 0, -1))};
  CHECK(throws_with([&] { hole_tool(spec); }, "no material ahead"));
}

// Staggered separate flanges intersect opposite sides of one drill footprint.
// An axial overlap is not a clear interval, even though the solids are separate.
void test_fuse720_to_next_complete_clearance() {
  const ShapePtr upper = extrude("F40", {rectangle(1, 10, 10, 19.5, 20)}, 12, 16);
  const ShapePtr stock = extrude("F41", {rectangle(2, 10, 10, 40, 20)}, 2, 6);
  HoleSpec spec = at_top(6);
  spec.positions = {gp_Ax1(gp_Pnt(30, 20, 16), gp_Dir(0, 0, -1))};
  spec.extent = HoleExtent::ToNext;
  const double segment = 9 * std::acos(0.5 / 3) - 0.5 * std::sqrt(9 - 0.25);
  for (const auto& interval : {std::pair<double,double>{10,14}, {8,12}, {8,10}}) {
    const double z0=interval.first, z1=interval.second;
    const ShapePtr lower = extrude("F42", {rectangle(3, 30.5, 10, 19.5, 20)}, z0, z1);
    // Overlap, contact, and genuinely clear interval respectively.
    const bool joined = z1 >= 12;
    const double depth = joined ? (16 - z0 + 10) / 2 : (4 + 16 - z1) / 2;
    spec.bodies = {upper, lower, stock};
    const ShapePtr tool = hole_tool(spec);
    std::printf("clearance z=[%.1f,%.1f] actual depth %.9f expected %.9f\n",
                z0, z1, volume(*tool) / (9*kPi), depth);
    CHECK_NEAR_TOL(volume(*tool), 9*kPi*depth, 1e-8);
    CHECK(BRepCheck_Analyzer(tool->occt()).IsValid());
    const BooleanResult cut = boolean(BooleanOp::Cut, {upper.get(), lower.get(), stock.get()}, *tool);
    CHECK(cut.touched == std::vector<bool>({true, joined, false}));
    CHECK(cut.pieces.size() == (joined ? 2u : 1u));
    for (const auto& p : cut.pieces) {
      CHECK(BRepCheck_Analyzer(p.shape->occt()).IsValid());
      CHECK(p.sources.size() == 1);
      if (p.sources == std::vector<std::size_t>{0}) {
        CHECK_NEAR_TOL(volume(*upper)-volume(*p.shape), 4*segment, 1e-8);
      } else if (p.sources == std::vector<std::size_t>{1}) {
        CHECK_NEAR_TOL(volume(*lower)-volume(*p.shape), (z1-z0)*segment, 1e-8);
      }
    }
    spec.bodies = {stock, lower, upper};
    CHECK_NEAR_TOL(volume(*hole_tool(spec)), 9*kPi*depth, 1e-8);
  }
}

// Fuse720 enclosure coupon: actual per-face shell followed by four blind
// bores and separate lid with four counterdrills. Independent reference:
// fuse720_counterdrill_shell_oracle.py (square coupon, not rounded enclosure).
void test_fuse720_counterdrill_shell() {
  struct Dimensions {
    double w, h, base_h, floor, lid_h, seat_depth;
  };
  constexpr double wall = 8, pilot = 1.65, blind = 7;
  constexpr double shank = 1.8, seat = 3.5, cone = 1.6;
  const double full_angle = 2 * std::atan((seat - shank) / cone);
  const Dimensions variants[] = {
      {100, 70, 16, 3, 5, 0.4},
      {112, 76, 19, 4, 5, 0.4},
      {112, 76, 19, 4, 6, 0.6},
  };
  for (const Dimensions& p : variants) {
    const ShapePtr blank = extrude("F10", {rectangle(1, 0, 0, p.w, p.h)}, 0, p.base_h);
    ShellSpec shell_spec;
    shell_spec.faces = {end_cap("F10", 1)};
    shell_spec.inside = wall;
    shell_spec.own = {{start_cap("F10", 1), p.floor, 0}};
    const ShapePtr housing = shell("F11", *blank, shell_spec);
    const double shell_expected = p.w * p.h * p.base_h -
        (p.w - 2 * wall) * (p.h - 2 * wall) * (p.base_h - p.floor);
    CHECK_NEAR_TOL(volume(*housing), shell_expected, 1e-9);
    CHECK(solids(*housing).size() == 1 && BRepCheck_Analyzer(housing->occt()).IsValid());
    CHECK(faces_named(*housing, "F11:offset(" + start_cap("F10", 1) + ")") == 1);

    HoleSpec pilots;
    pilots.feature = "F12";
    pilots.diameter = 2 * pilot;
    pilots.depth = blind;
    pilots.flat = true;
    HoleSpec seats;
    seats.feature = "F14";
    seats.type = HoleType::Counterdrill;
    seats.diameter = 2 * shank;
    seats.counterbore_diameter = 2 * seat;
    seats.counterbore_depth = p.seat_depth;
    seats.countersink_angle = full_angle;
    seats.extent = HoleExtent::ThroughAll;
    const ShapePtr lid = extrude("F13", {rectangle(5, 0, 0, p.w, p.h)},
                                 p.base_h, p.base_h + p.lid_h);
    seats.bodies = {lid};
    for (double x : {wall / 2, p.w - wall / 2}) {
      for (double y : {14.0, p.h - 14}) {
        pilots.positions.emplace_back(gp_Pnt(x, y, p.base_h), gp_Dir(0, 0, -1));
        seats.positions.emplace_back(gp_Pnt(x, y, p.base_h + p.lid_h), gp_Dir(0, 0, -1));
      }
    }
    const ShapePtr pilot_tool = hole_tool(pilots);
    const ShapePtr seat_tool = hole_tool(seats);
    CHECK(solids(*pilot_tool).size() == 4 && solids(*seat_tool).size() == 4);
    const BooleanResult base_result = boolean(BooleanOp::Cut, {housing.get()}, *pilot_tool);
    const BooleanResult lid_result = boolean(BooleanOp::Cut, {lid.get()}, *seat_tool);
    CHECK(base_result.pieces.size() == 1 && lid_result.pieces.size() == 1);
    if (base_result.pieces.size() != 1 || lid_result.pieces.size() != 1) {
      continue;
    }
    const Shape& base = *base_result.pieces.front().shape;
    const Shape& cover = *lid_result.pieces.front().shape;
    const double seat_volume = kPi * (seat * seat * p.seat_depth +
        cone * (seat * seat + seat * shank + shank * shank) / 3 +
        shank * shank * (p.lid_h - p.seat_depth - cone));
    CHECK_NEAR_TOL(volume(base), shell_expected - 4 * kPi * pilot * pilot * blind, 1e-9);
    CHECK_NEAR_TOL(volume(cover), p.w * p.h * p.lid_h - 4 * seat_volume, 1e-9);
    CHECK(BRepCheck_Analyzer(base.occt()).IsValid() && BRepCheck_Analyzer(cover.occt()).IsValid());
    CHECK(solids(base).size() == 1 && solids(cover).size() == 1);
    for (int i = 0; i < 4; ++i) {
      const std::string prefix = "F14:hole" + std::to_string(i);
      CHECK(faces_named(cover, prefix + ".cbore_wall") == 1);
      CHECK(faces_named(cover, prefix + ".cdrill") == 1);
      CHECK(faces_named(cover, prefix + ".wall") == 1);
      CHECK(cover.find_faces(prefix + ".tip").empty());
      CHECK(cover.find_edges(edge(prefix + ".cbore_wall", prefix + ".cdrill")).size() == 1);
      CHECK(cover.find_edges(edge(prefix + ".cdrill", prefix + ".wall")).size() == 1);
      // Outer mouth vs equal-radius inner seat: the same radius must never
      // authorize a different lip. Inspect native actual cap and incident wall.
      const std::string cap = end_cap("F13", 5);
      const std::array<std::string,2> names{cap, prefix + ".cbore_wall"};
      const auto mouth = cover.find_edges(edge(names[0], names[1]));
      const auto inner = cover.find_edges(edge(prefix + ".cbore_wall", prefix + ".cdrill"));
      const gp_Pnt center = seats.positions[static_cast<std::size_t>(i)].Location();
      const gp_Circ expected(gp_Ax2(center, gp_Dir(0,0,1)), seat);
      const gp_Circ wrong_plane(gp_Ax2(center.Translated(gp_Vec(0,0,-p.seat_depth)), gp_Dir(0,0,1)), seat);
      CHECK(is_complete_circular_rim(cover, mouth, expected, names));
      CHECK(find_complete_named_circular_rim(cover, expected, names) == mouth);
      CHECK(find_complete_named_circular_rim(cover, expected, {names[1], names[0]}) == mouth);
      CHECK(find_complete_named_circular_rim(cover, expected, {prefix + ".cbore_wall", prefix + ".cdrill"}).empty());
      CHECK(find_complete_named_circular_rim(cover, expected, {names[0], names[0]}).empty());
      CHECK(find_complete_named_circular_rim(cover, expected, {names[0], "missing exact face"}).empty());
      // Native name-alias and duplicate provenance negatives. The geometry is
      // deliberately identical: only the actual face-name map is altered.
      const auto cap_faces = cover.find_faces(names[0]);
      const auto wall_faces = cover.find_faces(names[1]);
      CHECK(cap_faces.size() == 1 && wall_faces.size() == 1);
      if (cap_faces.size() == 1 && wall_faces.size() == 1) {
        std::vector<Shape::NamedFace> alias_names, duplicate_names;
        for (int f = 0; f < cover.face_count(); ++f) {
          auto alias_keys = cover.face_names(f);
          auto duplicate_keys = alias_keys;
          if (f == cap_faces.front()) alias_keys.push_back("ambiguous additional cap name");
          if (f == wall_faces.front()) duplicate_keys = {names[0]};
          alias_names.push_back({cover.face(f), std::move(alias_keys)});
          duplicate_names.push_back({cover.face(f), std::move(duplicate_keys)});
        }
        const Shape aliased(cover.occt(), alias_names);
        const Shape duplicated(cover.occt(), duplicate_names);
        CHECK(find_complete_named_circular_rim(aliased, expected, names).empty());
        // Duplicate the cap name on another face while retaining the wall's
        // exact name. This must not succeed by simply taking the first cap.
        duplicate_names[static_cast<std::size_t>(wall_faces.front())].names = cover.face_names(wall_faces.front());
        for (int f = 0; f < cover.face_count(); ++f) {
          if (f != cap_faces.front() && f != wall_faces.front()) {
            duplicate_names[static_cast<std::size_t>(f)].names = {names[0]};
            break;
          }
        }
        const Shape duplicate_cap(cover.occt(), duplicate_names);
        CHECK(find_complete_named_circular_rim(duplicated, expected, names).empty());
        CHECK(find_complete_named_circular_rim(duplicate_cap, expected, names).empty());
      }
      CHECK(find_complete_named_circular_rim(base, expected, names).empty());
      CHECK(!is_complete_circular_rim(cover, inner, expected, names));
      CHECK(!is_complete_circular_rim(cover, inner, expected, {prefix + ".cbore_wall", prefix + ".cdrill"}));
      CHECK(!is_complete_circular_rim(cover, mouth, wrong_plane, names));
      CHECK(find_complete_named_circular_rim(cover, wrong_plane, names).empty());
      const gp_Circ reversed(gp_Ax2(center, gp_Dir(0,0,-1)), seat);
      CHECK(is_complete_circular_rim(cover, mouth, reversed, {names[1], names[0]}));
      const gp_Circ wrong_radius(gp_Ax2(center, gp_Dir(0,0,1)), shank);
      CHECK(!is_complete_circular_rim(cover, mouth, wrong_radius, names));
      CHECK(find_complete_named_circular_rim(cover, wrong_radius, names).empty());
      const gp_Circ wrong_center(gp_Ax2(center.Translated(gp_Vec(1,0,0)), gp_Dir(0,0,1)), seat);
      CHECK(!is_complete_circular_rim(cover, mouth, wrong_center, names));
      CHECK(!is_complete_circular_rim(base, mouth, expected, names));
      CHECK(!is_complete_circular_rim(cover, {}, expected, names));
      if (!mouth.empty()) {
        auto duplicate = mouth;
        duplicate.push_back(mouth.front());
        CHECK(!is_complete_circular_rim(cover, duplicate, expected, names));
      }
      CHECK(faces_named(base, "F12:hole" + std::to_string(i) + ".tip") == 1);
    }
    CHECK(edge_names_unique(base) && edge_names_unique(cover));

    BRepAlgoAPI_Common common(base.occt(), cover.occt());
    CHECK(common.IsDone());
    if (common.IsDone() && !common.Shape().IsNull()) {
      GProp_GProps mass;
      BRepGProp::VolumeProperties(common.Shape(), mass);
      CHECK(std::abs(mass.Mass()) < 1e-7);
    }
    HoleSpec impossible = seats;
    impossible.extent = HoleExtent::Distance;
    impossible.depth = p.seat_depth + cone / 2;
    CHECK(throws_with([&] { hole_tool(impossible); }, "shallower than the hole"));
    impossible = seats;
    impossible.counterbore_diameter = seats.diameter;
    CHECK(throws_with([&] { hole_tool(impossible); }, "wider than the hole"));

    // A failed tool calculation is not a document rollback test. Verify
    // only that the previous valid facade inputs remain unchanged.
    CHECK_NEAR_TOL(volume(*housing), shell_expected, 1e-9);
    CHECK_NEAR_TOL(volume(*lid), p.w * p.h * p.lid_h, 1e-9);
    CHECK_NEAR_TOL(volume(cover), p.w * p.h * p.lid_h - 4 * seat_volume, 1e-9);
  }
}

// A real counterdrill with an OCCT-split circular interface, not synthetic
// parameter intervals. Closed-edge division keeps the incident faces while
// replacing the native circles by arcs. Provenance uses the operation's exact
// replacement map, not geometric proximity or inferred face indices.
void test_fuse720_split_rim() {
  const ShapePtr lid = extrude("F20", {rectangle(1, 0, 0, 60, 40)}, 0, 5);
  HoleSpec seat;
  seat.feature = "F21";
  seat.type = HoleType::Counterdrill;
  seat.diameter = 3.6;
  seat.counterbore_diameter = 7;
  seat.counterbore_depth = 0.4;
  seat.countersink_angle = 2 * std::atan(1.7 / 1.6);
  seat.extent = HoleExtent::ThroughAll;
  seat.positions = {gp_Ax1(gp_Pnt(15, 20, 5), gp_Dir(0,0,-1)),
                    gp_Ax1(gp_Pnt(45, 20, 5), gp_Dir(0,0,-1))};
  seat.bodies = {lid};
  const auto cut = boolean(BooleanOp::Cut, {lid.get()}, *hole_tool(seat));
  CHECK(cut.pieces.size() == 1);
  if (cut.pieces.size() != 1) return;
  const Shape& cover = *cut.pieces.front().shape;
  const auto original_volume = volume(cover);
  const std::array<std::string,2> names{end_cap("F20", 1), "F21:hole0.cbore_wall"};
  const gp_Circ expected(gp_Ax2(gp_Pnt(15,20,5), gp_Dir(0,0,1)), 3.5);
  const gp_Circ lower(gp_Ax2(gp_Pnt(15,20,4.6), gp_Dir(0,0,1)), 3.5);
  const gp_Circ other(gp_Ax2(gp_Pnt(45,20,5), gp_Dir(0,0,1)), 3.5);
  CHECK(find_complete_named_circular_rim(cover, expected, names).size() == 1);
  {
    BRepBuilderAPI_Copy copy(cover.occt());
    ShapeUpgrade_ShapeDivideClosedEdges divide(copy.Shape());
    divide.SetNbSplitPoints(1);
    CHECK(divide.Perform());
    const TopoDS_Shape result = divide.Result();
    CHECK(!result.IsNull());
    if (result.IsNull()) return;
    std::vector<Shape::NamedFace> mapped;
    for (int f = 0; f < cover.face_count(); ++f) {
      const TopoDS_Shape face = divide.GetContext()->Apply(copy.ModifiedShape(cover.face(f)));
      CHECK(face.ShapeType() == TopAbs_FACE);
      if (face.ShapeType() == TopAbs_FACE) mapped.push_back({face, cover.face_names(f)});
    }
    const Shape split(result, mapped);
    CHECK(BRepCheck_Analyzer(split.occt()).IsValid());
    CHECK(split.face_count() == cover.face_count() && split.edge_count() > cover.edge_count());
    CHECK_NEAR_TOL(volume(split), original_volume, 1e-9);
    CHECK(faces_named(split, names[0]) == 1 && faces_named(split, names[1]) == 1);
    const auto joined = find_complete_named_circular_rim(split, expected, names);
    std::printf("split-rim real edges=%zu faces=%d volume=%.8f\n",
                joined.size(), split.face_count(), volume(split));
    CHECK(joined.size() == 2);
    if (joined.size() != 2) return;
    CHECK(is_complete_circular_rim(split, joined, expected, names));
    CHECK(find_complete_named_circular_rim(split, expected, {names[1], names[0]}) == joined);
    auto permuted = joined;
    std::reverse(permuted.begin(), permuted.end());
    CHECK(is_complete_circular_rim(split, permuted, expected, names));
    auto incomplete = joined;
    incomplete.pop_back();
    CHECK(!is_complete_circular_rim(split, incomplete, expected, names));
    auto duplicated = joined;
    duplicated.push_back(joined.front());
    CHECK(!is_complete_circular_rim(split, duplicated, expected, names));
    CHECK(find_complete_named_circular_rim(split, lower, names).empty());
    CHECK(find_complete_named_circular_rim(split, other, names).empty());
    const auto inner = find_complete_named_circular_rim(split, lower,
        {"F21:hole0.cbore_wall", "F21:hole0.cdrill"});
    CHECK(inner.size() == joined.size());
    CHECK(!is_complete_circular_rim(split, inner, expected, names));
    CHECK(!is_complete_circular_rim(split, inner, expected,
        {"F21:hole0.cbore_wall", "F21:hole0.cdrill"}));

    // Actual geometry persistence round-trip, including the native B-rep and
    // its face provenance. Edge indices are local to each revision.
    const auto reopened = deserialize_shape(serialize_shape(split));
    CHECK(BRepCheck_Analyzer(reopened->occt()).IsValid());
    CHECK(reopened->face_count() == split.face_count());
    CHECK(reopened->edge_count() == split.edge_count());
    CHECK_NEAR_TOL(volume(*reopened), original_volume, 1e-9);
    const auto reopened_rim = find_complete_named_circular_rim(*reopened, expected, names);
    CHECK(reopened_rim.size() == 2);
    CHECK(is_complete_circular_rim(*reopened, reopened_rim, expected, names));
    CHECK(find_complete_named_circular_rim(*reopened, lower, names).empty());
    // Replace one true arc by an independent coincident copy. The angular
    // coverage is still identical but the native vertices do not connect.
    // This adversary deliberately comprises two solids; it is not a valid
    // document repair target regardless of the geometric coincidence.
    BRepBuilderAPI_Copy independent(split.occt());
    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    builder.Add(compound, split.occt());
    builder.Add(compound, independent.Shape());
    std::vector<Shape::NamedFace> both_names;
    for (int f = 0; f < split.face_count(); ++f) {
      both_names.push_back({split.face(f), split.face_names(f)});
      both_names.push_back({independent.ModifiedShape(split.face(f)), split.face_names(f)});
    }
    const Shape both(compound, both_names);
    std::vector<int> mixed;
    for (std::size_t i = 0; i < joined.size(); ++i) {
      const auto& edge = split.edge(joined[i]);
      const TopoDS_Edge member = i == 0 ? TopoDS::Edge(independent.ModifiedShape(edge)) : edge;
      mixed.push_back(both.edge_index(member));
    }
    CHECK(std::all_of(mixed.begin(), mixed.end(), [](int i) { return i >= 0; }));
    CHECK(both.edge_index(split.edge(joined.front())) != mixed.front());
    CHECK(!is_complete_circular_rim(both, mixed, expected, names));
    CHECK(find_complete_named_circular_rim(both, expected, names).empty());
  }
  CHECK(find_complete_named_circular_rim(cover, expected, names).size() == 1);
  CHECK_NEAR_TOL(volume(cover), original_volume, 1e-9);
}

void test_fuse720_cover_finish() {
  constexpr double W=60, D=40, H=5, R=3.5, depth=0.4, c=0.2, f=0.6;
  const ShapePtr blank=extrude("F30", {rectangle(1,0,0,W,D)}, 0,H);
  HoleSpec seat;
  seat.feature="F31"; seat.type=HoleType::Counterdrill; seat.diameter=3.6;
  seat.counterbore_diameter=2*R; seat.counterbore_depth=depth;
  seat.countersink_angle=2*std::atan(1.7/1.6); seat.extent=HoleExtent::ThroughAll;
  seat.positions={gp_Ax1(gp_Pnt(15,20,H),gp_Dir(0,0,-1)),
                  gp_Ax1(gp_Pnt(45,20,H),gp_Dir(0,0,-1))}; seat.bodies={blank};
  const auto cut=boolean(BooleanOp::Cut,{blank.get()},*hole_tool(seat));
  CHECK(cut.pieces.size()==1); if(cut.pieces.size()!=1)return;
  const Shape& cover=*cut.pieces.front().shape;
  const double V=volume(cover);
  const auto original_bytes=serialize_shape(cover);
  const auto valid=[](const Shape& s){return solids(s).size()==1 && BRepCheck_Analyzer(s.occt()).IsValid();};
  const std::string cap=end_cap("F30",1);
  const std::array<std::string,2> mouth_names{cap,"F31:hole0.cbore_wall"};
  const gp_Circ mouth(gp_Ax2(gp_Pnt(15,20,H),gp_Dir(0,0,1)),R);
  const gp_Circ seat_inner(gp_Ax2(gp_Pnt(15,20,H-depth),gp_Dir(0,0,1)),R);
  const gp_Circ other_mouth(gp_Ax2(gp_Pnt(45,20,H),gp_Dir(0,0,1)),R);
  const std::array<std::string,2> seat_names{"F31:hole0.cbore_wall","F31:hole0.cdrill"};
  const std::array<std::string,2> other_names{cap,"F31:hole1.cbore_wall"};
  CHECK(valid(cover));
  const auto control=find_complete_named_circular_rim(cover,mouth,mouth_names);
  CHECK(control.size()==1); if(control.size()!=1)return;
  ChamferSpec bevel; bevel.distance=c;
  const ShapePtr single=chamfer("F32", cover, {cover.edge_name(control.front())}, bevel);
  const double bevel_loss=kPi*(R*c*c+c*c*c/3);
  CHECK(valid(*single)); CHECK_NEAR_TOL(V-volume(*single),bevel_loss,1e-7);
  CHECK(!find_complete_named_circular_rim(*single,seat_inner,seat_names).empty());
  CHECK(!find_complete_named_circular_rim(*single,other_mouth,other_names).empty());
  CHECK(find_complete_named_circular_rim(*single,mouth,mouth_names).empty());

  // Force a real topological split while retaining its exact incident faces.
  BRepBuilderAPI_Copy copy(cover.occt());
  ShapeUpgrade_ShapeDivideClosedEdges divider(copy.Shape());
  divider.SetNbSplitPoints(1);
  CHECK(divider.Perform());
  std::vector<Shape::NamedFace> mapped;
  for(int i=0;i<cover.face_count();++i){
    const auto face=divider.GetContext()->Apply(copy.ModifiedShape(cover.face(i)));
    CHECK(face.ShapeType()==TopAbs_FACE);
    if(face.ShapeType()==TopAbs_FACE)mapped.push_back({face,cover.face_names(i)});
  }
  const Shape split(divider.Result(),mapped);
  CHECK(valid(split)); CHECK_NEAR_TOL(volume(split),V,1e-9);
  const auto split_bytes=serialize_shape(split);
  const auto arcs=find_complete_named_circular_rim(split,mouth,mouth_names);
  CHECK(arcs.size()==2); if(arcs.size()!=2)return;
  std::vector<std::string> names;
  for(int a:arcs) names.push_back(split.edge_name(a));
  CHECK(!names[0].empty() && !names[1].empty() && names[0]!=names[1]);
  std::printf("finish split selected %s + %s\n",names[0].c_str(),names[1].c_str());
  const auto bevelled=chamfer("F32",split,names,bevel);
  CHECK(valid(*bevelled)); CHECK_NEAR_TOL(V-volume(*bevelled),bevel_loss,1e-7);
  CHECK(!find_complete_named_circular_rim(*bevelled,seat_inner,seat_names).empty());
  CHECK(!find_complete_named_circular_rim(*bevelled,other_mouth,other_names).empty());
  CHECK(find_complete_named_circular_rim(*bevelled,mouth,mouth_names).empty());
  // The bottom/front edge is geometrically far from the drilled seats. The
  // second feature must neither change their walls nor recover stale rim IDs.
  const std::string outer=edge(start_cap("F30",1),side("F30",1,0));
  CHECK(bevelled->find_edges(outer).size()==1);
  const auto finished=fillet("F33",*bevelled,{outer},f);
  CHECK(valid(*finished));
  const auto single_finished=fillet("F33",*single,{outer},f);
  CHECK(valid(*single_finished));
  GProp_GProps overlap_properties;
  BRepAlgoAPI_Common overlap(finished->occt(),single_finished->occt());
  CHECK(overlap.IsDone());
  if(overlap.IsDone()){
    BRepGProp::VolumeProperties(overlap.Shape(),overlap_properties);
    CHECK_NEAR_TOL(overlap_properties.Mass(),volume(*finished),1e-9);
    CHECK_NEAR_TOL(overlap_properties.Mass(),volume(*single_finished),1e-9);
  }
  CHECK_NEAR_TOL(volume(*bevelled)-volume(*finished),W*fillet_loss(f),1e-7);
  CHECK_NEAR_TOL(V-volume(*finished),bevel_loss+W*fillet_loss(f),1e-7);
  CHECK(!find_complete_named_circular_rim(*finished,seat_inner,seat_names).empty());
  CHECK(!find_complete_named_circular_rim(*finished,other_mouth,other_names).empty());
  // A genuine 45-degree conical B-rep across the selected mouth; both axial
  // ring endpoints are measured by their actual analytic circular curves.
  int cone_faces=0, top_rings=0, lower_rings=0;
  for(int i=0;i<finished->face_count();++i){
    const BRepAdaptor_Surface surface(finished->face(i));
    if(surface.GetType()==GeomAbs_Cone){
      const auto cone=surface.Cone();
      if(std::abs(cone.Axis().Location().X()-15)<1e-7 &&
         std::abs(cone.Axis().Location().Y()-20)<1e-7 &&
         std::abs(std::abs(cone.SemiAngle())-kPi/4)<1e-7)++cone_faces;
    }
  }
  for(int i=0;i<finished->edge_count();++i){
    const BRepAdaptor_Curve curve(finished->edge(i));
    if(curve.GetType()!=GeomAbs_Circle)continue;
    const auto circle=curve.Circle();
    const auto p=circle.Location();
    if(std::abs(p.X()-15)>1e-7 || std::abs(p.Y()-20)>1e-7)continue;
    if(std::abs(p.Z()-H)<1e-7 && std::abs(circle.Radius()-(R+c))<1e-7)++top_rings;
    if(std::abs(p.Z()-(H-c))<1e-7 && std::abs(circle.Radius()-R)<1e-7)++lower_rings;
  }
  CHECK(cone_faces>0 && top_rings>0 && lower_rings>0);
  const auto reopened=deserialize_shape(serialize_shape(*finished));
  CHECK(valid(*reopened));
  CHECK_NEAR_TOL(volume(*reopened),volume(*finished),1e-9);
  CHECK(reopened->face_count()==finished->face_count());
  CHECK(reopened->edge_count()==finished->edge_count());
  CHECK(!find_complete_named_circular_rim(*reopened,seat_inner,seat_names).empty());
  CHECK(!find_complete_named_circular_rim(*reopened,other_mouth,other_names).empty());
  // No valid edge can be fabricated from a missing exact incident name.
  bool refused=false;
  try { const auto invalid=chamfer("F34",*reopened,{"nonexistent exact edge selection"},bevel); (void)invalid; }
  catch (const std::exception& e) { refused=true; std::printf("finish negative rejected: %s\n",e.what()); }
  CHECK(refused);
  CHECK(valid(cover)); CHECK(valid(split)); CHECK_NEAR_TOL(volume(cover),V,1e-9);
  CHECK_NEAR_TOL(volume(split),V,1e-9); CHECK_NEAR_TOL(volume(*finished),V-bevel_loss-W*fillet_loss(f),1e-7);
  CHECK(serialize_shape(cover)==original_bytes); CHECK(serialize_shape(split)==split_bytes);
  std::printf("finish analytic loss: chamfer %.9f (expected %.9f), fillet %.9f (expected %.9f), final %.9f mm3\n",
              V-volume(*bevelled),bevel_loss,volume(*bevelled)-volume(*finished),W*fillet_loss(f),volume(*finished));
}

} // namespace

void hole_tests() {
  guarded("test_blind_holes", test_blind_holes);
  guarded("test_through_and_types", test_through_and_types);
  guarded("test_targets_and_positions", test_targets_and_positions);
  guarded("test_press_fits", test_press_fits);
  guarded("test_print_shapes", test_print_shapes);
  guarded("test_nut_pockets", test_nut_pockets);
  guarded("test_print_bridging", test_print_bridging);
  guarded("test_follow_target", test_follow_target);
  guarded("test_to_next", test_to_next);
  guarded("test_fuse720_to_next_complete_clearance", test_fuse720_to_next_complete_clearance);
  guarded("test_fuse720_counterdrill_shell", test_fuse720_counterdrill_shell);
  guarded("test_fuse720_split_rim", test_fuse720_split_rim);
  guarded("test_fuse720_cover_finish", test_fuse720_cover_finish);
}

} // namespace test
