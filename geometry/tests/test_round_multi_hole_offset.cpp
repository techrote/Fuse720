// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <BRepCheck_Analyzer.hxx>
#include <TopExp_Explorer.hxx>
#include "check_core.hpp"
#include "bundled_test.hpp"
#include "mitcad/geometry/profile.hpp"
#include "mitcad/geometry/profile_offset.hpp"
#include "mitcad/geometry/query.hpp"
#include "mitcad/geometry/extrude.hpp"
#include "mitcad/geometry/naming.hpp"
namespace {
using namespace mitcad::geometry;
template<class F> bool throws_with(F fn,const std::string& text){try{fn();}catch(const std::invalid_argument& e){return std::string(e.what()).find(text)!=std::string::npos;}return false;}
Region plate(bool separate=false) {
  Region r=rectangle_region(0,0,48,24);r.name="vent";
  for(int i=0;i<3;++i){Segment e;e.kind=SegmentKind::Circle;e.name=std::string("hole")+char('A'+i);e.center=gp_Pnt2d(i==2&&separate?36:12+8*i,12);e.radius=3;r.loops.push_back(Loop{{e}});}
  return r;
}
double analytic(double d,bool separate) {
  double r=3-d,lens=0;
  if(r>4)lens=2*r*r*std::acos(4/r)-4*std::sqrt(4*r*r-64.0); // 2r^2 acos(D/2r) - D/2 sqrt(4r^2-D^2)
  return (48+2*d)*(24+2*d)-3*test::kPi*r*r+(separate?1:2)*lens;
}
void verify(const Frame& f,const Region& r,double d,double area,size_t loops) {
  const auto out=offset_regions(f,{r},d);
  CHECK(out.size()==1 && out[0].name=="vent");CHECK(out[0].loops.size()==loops);
  const auto planar=profile_shape(f,out);
  CHECK(BRepCheck_Analyzer(planar->occt(),true,true).IsValid());
  CHECK_NEAR_TOL(mass_properties(*planar).area,area,1e-7);
  std::set<std::string> holes;
  for(size_t i=1;i<out[0].loops.size();++i)for(const auto& e:out[0].loops[i].segments){holes.insert(e.name);CHECK(e.kind==SegmentKind::Circle||e.kind==SegmentKind::Arc);CHECK_NEAR_TOL(e.radius,3-d,1e-7);}
  std::set<std::string> expected;
  for(size_t i=1;i<r.loops.size();++i)expected.insert(r.loops[i].segments.front().name);
  CHECK(holes==expected);
  ExtrudeSpec e;e.feature="vent-clearance";e.frame=f;e.direction=f.normal();e.regions=out;e.end=4;
  const auto solid=extrude(e);
  CHECK(BRepCheck_Analyzer(solid->occt(),true,true).IsValid());
  TopExp_Explorer counter(solid->occt(),TopAbs_SOLID);CHECK(counter.More());if(counter.More())counter.Next();CHECK(!counter.More());
  CHECK_NEAR_TOL(mass_properties(*solid).volume,4*area,1e-6);
  for(const auto& n:expected)CHECK(!solid->find_faces(face_name("vent-clearance","side",n)).empty());
  printf("d %.6f native area %.9f volume %.9f holes %zu\n",d,mass_properties(*planar).area,mass_properties(*solid).volume,out[0].loops.size()-1);
}
}
MITCAD_BUNDLED_TEST(round_multi_hole_offset) {
 test::guarded("separated three vent holes",[]{verify(Frame(),plate(),-.5,analytic(-.5,false),4);});
 test::guarded("near-touch three holes remain internal",[]{verify(Frame(),plate(),-.999,analytic(-.999,false),4);});
 test::guarded("point touch refused",[]{CHECK(throws_with([]{offset_regions(Frame(),{plate()},-1.);},"round holes touch at a point"));});
 for(double d:{-1.001,-1.5,-2.5})test::guarded("merged three-hole vent union",[d]{verify(Frame(),plate(),d,analytic(d,false),2);});
 test::guarded("merged pair and distinct third",[]{verify(Frame(),plate(true),-1.5,analytic(-1.5,true),3);});
 test::guarded("tilted local sketch with merged three vents",[]{
   Frame f;f.origin=gp_Pnt(5,4,3);f.x_axis=gp_Dir(0,1,0);f.y_axis=gp_Dir(0,0,1);
   verify(f,plate(),-1.5,analytic(-1.5,false),2);
 });
 test::guarded("ring of three vent voids would retain a disconnected island",[]{
   auto r=plate();r.loops[1].segments[0].center=gp_Pnt2d(16,9);
   r.loops[2].segments[0].center=gp_Pnt2d(24,9);
   r.loops[3].segments[0].center=gp_Pnt2d(20,9+4*std::sqrt(3.));
   CHECK(throws_with([&]{offset_regions(Frame(),{r},-1.2);},"splits a profile into separate pieces"));
 });
 test::guarded("actual overlapping triangle, no material island",[]{
   auto r=plate();r.loops[1].segments[0].center=gp_Pnt2d(16,9);
   r.loops[2].segments[0].center=gp_Pnt2d(24,9);
   r.loops[3].segments[0].center=gp_Pnt2d(20,9+4*std::sqrt(3.));
   const double d=-1.8,rad=3-d,side=8.,h=std::sqrt(rad*rad-side*side/4);
   const double lens=2*rad*rad*std::acos(side/(2*rad))-.5*side*std::sqrt(4*rad*rad-side*side);
   const double inner=std::sqrt(3.)*(h-side*std::sqrt(3.)/6);
   const double angle=2*std::asin(inner/(2*rad));
   const double triple=std::sqrt(3.)*inner*inner/4+1.5*rad*rad*(angle-std::sin(angle));
   verify(Frame(),r,d,(48+2*d)*(24+2*d)-3*test::kPi*rad*rad+3*lens-triple,2);
 });
 test::guarded("four-hole vent strip with three overlaps",[]{
   Region r=rectangle_region(0,0,56,24);r.name="vent";
   for(int i=0;i<4;++i){Segment e;e.kind=SegmentKind::Circle;e.name=std::string("hole")+char('A'+i);e.center=gp_Pnt2d(12+8*i,12);e.radius=3;r.loops.push_back(Loop{{e}});}
   const double d=-1.5,rad=3-d,lens=2*rad*rad*std::acos(4/rad)-4*std::sqrt(4*rad*rad-64);
   verify(Frame(),r,d,(56+2*d)*(24+2*d)-4*test::kPi*rad*rad+3*lens,2);
 });
 test::guarded("ordinary outward",[]{verify(Frame(),plate(),1.,analytic(1.,false),4);});
 test::guarded("outer reach refused",[]{CHECK(throws_with([]{offset_regions(Frame(),{plate()},-4.5);},"hole reach"));});
 return test::failures?1:0;
}
