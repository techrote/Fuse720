// SPDX-License-Identifier: MIT
#include "../../framework/Fuse720CutScopeReview.hpp"
#include <QCoreApplication>
#include <iostream>
using namespace mitcad::fuse720;
int main(int argc,char** argv) {
  QCoreApplication app(argc,argv);
  int passed=0, failed=0;
  const auto check=[&](bool okay,const char* name){if(okay){++passed;std::cout<<"PASS "<<name<<std::endl;}else{++failed;std::cerr<<"FAIL "<<name<<std::endl;}};
  const auto scope=[](QString type,QJsonArray included={}){return QJsonObject{{"targets",QJsonObject{{"type",type},{"included",included}}}};};
  const auto automatic=scope("automatic"), explicitEmpty=scope("explicit"), explicitOne=scope("explicit",QJsonArray{QJsonObject{{"component","C1"}}});
  const QJsonObject good{{"mode","automatic"},{"can_commit",true}}, blocked{{"mode","automatic"},{"can_commit",false}};
  const auto review=[](const QJsonObject& s,const QJsonObject& r,bool current){return cutScopeReview(WorkspaceProfile::B,s,r,current);};
  check(cutScopeReview(WorkspaceProfile::A,automatic,good,true).isEmpty(),"A unchanged");
  check(review(automatic,good,true).contains("newly intersecting eligible"),"automatic dynamic scope");
  check(review(automatic,good,true).contains("Current preview"),"current report");
  check(review(automatic,blocked,true).contains("cannot be committed"),"explicit report refusal");
  check(review(automatic,blocked,false).contains("not current"),"stale report");
  check(!review(automatic,blocked,false).contains("cannot be committed"),"stale refusal not reused");
  check(review(explicitEmpty,{},false).contains("no components included"),"empty explicit scope");
  check(review(explicitOne,{},false).contains("only included components"),"nonempty explicit scope");
  check(review(explicitEmpty,good,true).contains("does not match"),"changed scope mode");
  check(review({},good,false).contains("not yet known"),"unknown scope");
  check(!review(automatic,QJsonObject{{"mode","automatic"}},true).contains("cannot be committed"),"missing can_commit not fabricated");
  check(review(automatic,{},true).contains("not current"),"empty report cannot be current");
  check(review(automatic,good,false).contains("Wait"),"same mode changed stale");
  check(automatic==scope("automatic") && good.value("can_commit").toBool(),"immutable input");
  std::cout<<passed<<" passed, "<<failed<<" failed"<<std::endl; return failed?1:0;
}
