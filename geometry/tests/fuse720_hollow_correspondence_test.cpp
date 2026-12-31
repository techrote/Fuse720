// SPDX-License-Identifier: MIT
// Standalone, dependency-free qualification of the exact production
// correspondence helper. Does not exercise OCCT geometry.
#include "../src/hollow_correspondence.hpp"
#include <cassert>
#include <cstdio>
using namespace mitcad::geometry::detail;
using Rows = std::vector<std::vector<std::string>>;
int main() {
  HollowSectionKeys sections = {{{"outer0"}, {"a0","a0-side"}, {"b0"}},
                                {{"outer1"}, {"b1"}, {"a1"}},
                                {{"outer2"}, {"a2"}, {"b2"}}};
  Rows rows = {{"a0","a1","a2"}, {"b0","b1","b2"}};
  std::vector<std::vector<std::size_t>> expected = {{1,2,1},{2,1,2}};
  assert(hollow_correspondence(sections, rows)==expected);
  rows[0][0]="a0-side"; // different named edge of same opening
  assert(hollow_correspondence(sections,rows)==expected);
  std::swap(rows[0],rows[1]);
  std::swap(expected[0],expected[1]);
  assert(hollow_correspondence(sections,rows)==expected);
  int refused=0;
  auto reject=[&](const HollowSectionKeys& k,const Rows& m,const std::string& text){
    try { hollow_correspondence(k,m); }
    catch(const std::invalid_argument& e) { assert(std::string(e.what()).find(text)!=std::string::npos); ++refused; return; }
    assert(false && "accepted malformed hole correspondence");
  };
  reject(sections,{},"explicit");
  reject(sections,{{"a0","a1"}},"one segment");
  reject(sections,{{"a0","a1","a2"}},"unmatched");
  reject(sections,{{"a0","a1","a2"},{"a0-side","b1","b2"}},"repeated");
  reject(sections,{{"outer0","a1","a2"},{"b0","b1","b2"}},"ambiguous");
  reject(sections,{{"missing","a1","a2"},{"b0","b1","b2"}},"absent");
  auto duplicate=sections; duplicate[1][1].push_back("a1");
  reject(duplicate,rows,"ambiguous");
  auto filled=sections; filled[1].resize(1);
  reject(filled,rows,"region with holes");
  auto more=sections; more[1].push_back({"c1"});
  reject(more,rows,"unmatched");
  reject(sections,{{"","a1","a2"},{"b0","b1","b2"}},"absent");
  std::printf("3 stable-key positive controls, %d refusal controls passed\n",refused);
}
