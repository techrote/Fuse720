// SPDX-License-Identifier: MIT
#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <string>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <TopExp_Explorer.hxx>

#include "check_core.hpp"
#include "bundled_test.hpp"
#include "mitcad/geometry/hole.hpp"
#include "mitcad/geometry/query.hpp"

namespace {
using namespace mitcad::geometry;

HoleSpec polygon(double stale_nominal) {
  HoleSpec spec;
  spec.feature="PressFit";
  spec.positions={gp_Ax1(gp_Pnt(30,20,20),gp_Dir(0,0,-1))};
  spec.press_fit=PressFit::Polygon;
  spec.press_fit_count=4;
  spec.press_fit_inner=4.8;
  spec.press_fit_angle=test::kPi/4;
  spec.depth=10;
  spec.diameter=stale_nominal;
  return spec;
}

void valid_solid(const Shape& s) {
  TopExp_Explorer it(s.occt(),TopAbs_SOLID);
  CHECK(it.More());
  if(it.More())it.Next();
  CHECK(!it.More());
  CHECK(BRepCheck_Analyzer(s.occt(),true,true).IsValid());
}

int named(const Shape& s,const std::string& role) {
  return static_cast<int>(s.find_faces("PressFit:hole0."+role).size());
}

void check_tool_and_cut(const ShapePtr& body,HoleSpec spec,double removed,int face_count) {
  const auto tool=hole_tool(spec);
  CHECK(tool != nullptr);
  if(!tool)return;
  valid_solid(*tool);
  CHECK(tool->face_count()==face_count);
  CHECK(named(*tool,"top")==1 && named(*tool,"tip")==1);
  if(spec.press_fit==PressFit::Polygon) {
    for(int i=0;i<spec.press_fit_count;++i)CHECK(named(*tool,"flat"+std::to_string(i))==1);
  } else {
    for(int i=0;i<spec.press_fit_count;++i) {
      CHECK(named(*tool,"wall"+std::to_string(i))==1);
      CHECK(named(*tool,"rib"+std::to_string(i)+".side0")==1);
      CHECK(named(*tool,"rib"+std::to_string(i)+".side1")==1);
    }
  }
  // Independent native Boolean and analytic removed volume. Do not use a
  // duplicate call to hole_tool as the oracle or rely on the UI nominal size.
  BRepAlgoAPI_Cut cut;
  NCollection_List<TopoDS_Shape> args,tools;
  args.Append(body->occt());tools.Append(tool->occt());
  cut.SetArguments(args);cut.SetTools(tools);cut.SetNonDestructive(true);cut.Build();
  CHECK(cut.IsDone() && !cut.HasErrors());
  if(!cut.IsDone() || cut.HasErrors())return;
  const Shape result(cut.Shape());
  valid_solid(result);
  const double actual=volume(*body)-volume(result);
  CHECK_NEAR_TOL(actual,removed,1e-7);
  CHECK_NEAR_TOL(volume(*body),48000.,1e-9);
  std::printf("press fit %d nominal %.9g: actual removed %.12g expected %.12g, tool faces %d\n",
              static_cast<int>(spec.press_fit),spec.diameter,actual,removed,tool->face_count());
}

void reject(HoleSpec spec,const char* reason) {
  bool ok=false;
  try{(void)hole_tool(spec);}catch(const std::exception& e){ok=std::string(e.what()).find(reason)!=std::string::npos;std::printf("refusal: %s\n",e.what());}
  CHECK(ok);
}
} // namespace

MITCAD_BUNDLED_TEST(press_fit_active_size) {
  const auto body=std::make_shared<Shape>(BRepPrimAPI_MakeBox(60.,40.,20.).Shape());
  // Explicit dummy diameter vs documented inactive diameter omitted.
  test::guarded("ordinary polygon control",[&]{check_tool_and_cut(body,polygon(5.),4.8*4.8*10.,6);});
  test::guarded("polygon with unset circular diameter",[&]{check_tool_and_cut(body,polygon(0.),4.8*4.8*10.,6);});
  test::guarded("polygon with stale negative inactive diameter",[&]{check_tool_and_cut(body,polygon(-1.),4.8*4.8*10.,6);});
  test::guarded("hex through-all without nominal circular size",[&]{
    auto s=polygon(0.);s.press_fit_count=6;s.extent=HoleExtent::ThroughAll;s.bodies={body};
    check_tool_and_cut(body,s,std::sqrt(3.)/2.*4.8*4.8*20.,8);
  });
  auto ribs=polygon(8.);
  ribs.press_fit=PressFit::CrushRibs;ribs.press_fit_count=3;ribs.press_fit_inner=7.8;ribs.press_fit_bore=8.4;
  ribs.extent=HoleExtent::ThroughAll;ribs.bodies={body};ribs.press_fit_angle=0;
  const double r=4.2,half=std::asin(.3/r),area=test::kPi*r*r-3.*(r*r*half-3.9*r*std::sin(half));
  test::guarded("ordinary crush-rib control",[&]{check_tool_and_cut(body,ribs,area*20.,11);});
  test::guarded("crush-rib shape with unset circular diameter",[&]{auto s=ribs;s.diameter=0.;check_tool_and_cut(body,s,area*20.,11);});
  test::guarded("crush-rib with inactive nonfinite nominal",[&]{auto s=ribs;s.diameter=std::numeric_limits<double>::quiet_NaN();check_tool_and_cut(body,s,area*20.,11);});
  test::guarded("active dimensions still validated",[&]{
    auto s=polygon(0.);s.press_fit=PressFit::None;reject(s,"hole diameter");
    s.diameter=-1.;reject(s,"hole diameter");
    s=polygon(0.);s.press_fit_inner=0.;reject(s,"press fit inner diameter");
    s=polygon(0.);s.press_fit_count=2;reject(s,"at least 3");
    s=ribs;s.diameter=0.;s.press_fit_bore=7.8;reject(s,"bore must be wider");
    s=polygon(0.);s.depth=0.;reject(s,"hole depth");
    s=polygon(0.);s.type=HoleType::NutPocket;reject(s,"no press fit");
  });
  test::guarded("ordinary circular depth and plane-follow controls",[&]{
    auto s=polygon(6.);s.press_fit=PressFit::None;s.flat=true;
    auto blind=hole_tool(s);valid_solid(*blind);
    CHECK_NEAR_TOL(volume(*blind),test::kPi*9.*10.,1e-9);
    CHECK(named(*blind,"wall")==1 && named(*blind,"tip")==1);
    s.extent=HoleExtent::Target;s.follow_target=true;
    Target target;target.plane=gp_Pln(gp_Pnt(30,20,7),gp_Dir(.2,0,1));s.target=target;
    auto followed=hole_tool(s);valid_solid(*followed);
    CHECK_NEAR_TOL(volume(*followed),test::kPi*9.*13.,1e-7);
    CHECK(named(*followed,"wall")==1 && named(*followed,"tip")==1);
  });
  test::guarded("positive after refusals",[&]{check_tool_and_cut(body,polygon(0.),4.8*4.8*10.,6);});
  return test::failures?1:0;
}
