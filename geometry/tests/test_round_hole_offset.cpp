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
Region plate(double r1=3,double r2=3,double cx2=19,double cy2=10) {
  Region r=rectangle_region(0,0,30,20);r.name="plate";
  for(int i=0;i<2;++i){Segment e;e.kind=SegmentKind::Circle;e.name=i==0?"left":"right";e.center=i==0?gp_Pnt2d(11,10):gp_Pnt2d(cx2,cy2);e.radius=i==0?r1:r2;r.loops.push_back(Loop{{e}});}
  return r;
}
double analytic(double d,double a,double b,double D) {
  a-=d;b-=d;double lens=0;
  if(D<a+b){
    const double p=std::acos((D*D+a*a-b*b)/(2*D*a)),q=std::acos((D*D+b*b-a*a)/(2*D*b));
    lens=a*a*p+b*b*q-.5*std::sqrt((-D+a+b)*(D+a-b)*(D-a+b)*(D+a+b));
  }
  return (30+2*d)*(20+2*d)-test::kPi*(a*a+b*b)+lens;
}
void verify(const Frame& f,const Region& r,double d,double area,size_t loops) {
  const auto out=offset_regions(f,{r},d);
  CHECK(out.size()==1 && out[0].name=="plate");CHECK(out[0].loops.size()==loops);
  const auto planar=profile_shape(f,out);
  CHECK(BRepCheck_Analyzer(planar->occt(),true,true).IsValid());
  CHECK_NEAR_TOL(mass_properties(*planar).area,area,1e-7);
  std::set<std::string> holes;
  for(size_t i=1;i<out[0].loops.size();++i)for(const auto& e:out[0].loops[i].segments){
    holes.insert(e.name);
    CHECK(e.kind==(loops==3?SegmentKind::Circle:SegmentKind::Arc));
  }
  CHECK(holes==std::set<std::string>({"left","right"}));
  ExtrudeSpec e;e.feature="clearance";e.frame=f;e.direction=f.normal();e.regions=out;e.end=5;
  const auto solid=extrude(e);
  CHECK(BRepCheck_Analyzer(solid->occt(),true,true).IsValid());
  TopExp_Explorer counter(solid->occt(),TopAbs_SOLID);CHECK(counter.More());if(counter.More())counter.Next();CHECK(!counter.More());
  CHECK_NEAR_TOL(mass_properties(*solid).volume,5*area,1e-6);
  CHECK(!solid->find_faces(face_name("clearance","side","left")).empty());
  CHECK(!solid->find_faces(face_name("clearance","side","right")).empty());
  printf("d %.6f real area %.9f, extruded volume %.9f, holes %zu\n",d,mass_properties(*planar).area,mass_properties(*solid).volume,out[0].loops.size()-1);
}
}
MITCAD_BUNDLED_TEST(round_hole_offset) {
 test::guarded("ordinary separated round holes",[]{verify(Frame(),plate(),-.5,analytic(-.5,3,3,8),3);});
 test::guarded("two near round holes retained",[]{verify(Frame(),plate(),-.999,analytic(-.999,3,3,8),3);});
 test::guarded("point touch refused",[]{CHECK(throws_with([]{offset_regions(Frame(),{plate()},-1.);},"two round holes touch at a point"));});
 for(double d:{-1.001,-1.5,-2.5})test::guarded("overlap exact union and names",[d]{verify(Frame(),plate(),d,analytic(d,3,3,8),2);});
 test::guarded("unequal oblique pair tilted plane",[]{
  Frame f;f.origin=gp_Pnt(5,4,3);f.x_axis=gp_Dir(0,1,0);f.y_axis=gp_Dir(0,0,1);
  verify(f,plate(2.5,3.,18.,11.5),-1.2,analytic(-1.2,2.5,3.,std::hypot(7.,1.5)),2);
 });
 test::guarded("outer reach refused",[]{CHECK(throws_with([]{offset_regions(Frame(),{plate()},-3.5);},"hole reach"));});
 test::guarded("outward controls unchanged",[]{verify(Frame(),plate(),1.,analytic(1.,3,3,8),3);});
 test::guarded("after refusal positive",[]{verify(Frame(),plate(),-1.5,analytic(-1.5,3,3,8),2);});
 return test::failures?1:0;
}

