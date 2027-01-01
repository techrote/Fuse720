// SPDX-License-Identifier: MIT
// Browser row de-duplication is per placed occurrence, not per definition.
#include "UnitTests.hpp"
#include "browser/SelectionSets.hpp"
#include <cstdio>
namespace {
using namespace mitcad;
int failures=0;
void check(bool ok,const char* name) {
 if(!ok){std::fprintf(stderr,"browser selection occurrences: %s\n",name);++failures;}
}
BrowserNode feature(QString occurrence) {
 BrowserNode n;
 n.type=BrowserNode::Type::Feature;
 n.uid=QStringLiteral("F3");
 n.occurrence=occurrence;
 return n;
}
BrowserNode body(QString occurrence,QString uid=QStringLiteral("F3.b0")) {
 BrowserNode n;
 n.type=BrowserNode::Type::Body;
 n.uid=uid;
 n.occurrence=occurrence;
 return n;
}
}
int browserSelectionOccurrencesTests() {
 failures=0;
 const auto f1=feature(QStringLiteral("O1/O4"));
 const auto b1=body(f1.occurrence);
 const auto b2=body(QStringLiteral("O2/O4"));
 const auto root=body(QString());
 const auto b3=body(f1.occurrence,QStringLiteral("F5.b0"));
 const auto f2=feature(b2.occurrence);
 check(setMembersOf(QVector<BrowserNode>{b1,f1})==QJsonArray{setMemberOf(f1)},"same placed feature collapses only its own body");
 check(setMembersOf(QVector<BrowserNode>{f1,b2})==QJsonArray({setMemberOf(f1),setMemberOf(b2)}),"different nested placement keeps separately selected body");
 check(setMembersOf(QVector<BrowserNode>{root,f1,b1,b2,b3,b2})==QJsonArray({setMemberOf(root),setMemberOf(f1),setMemberOf(b2),setMemberOf(b3)}),"root and unrelated output retained, same body row only once");
 check(setMembersOf(QVector<BrowserNode>{b1,f1,b2,f2})==QJsonArray({setMemberOf(f1),setMemberOf(f2)}),"two selected placed features retain both and collapse respective bodies");
 const auto fr=feature(QString());
 check(setMembersOf(QVector<BrowserNode>{fr,b1,root})==QJsonArray({setMemberOf(fr),setMemberOf(b1)}),"root feature cannot consume a placed body");
 BrowserNode linked=b1;linked.selectionSet=QStringLiteral("Stored");
 check(setDropMembers({f1,b1,b2,b3,linked},{f1})==QJsonArray({setMemberOf(b2),setMemberOf(b3)}),"drag into set retains other placed body, filters existing member/links");
 check(setDropMembers({f1,b2},{f1,b2}).isEmpty(),"same already stored exact placed members remain no-op");
 return failures;
}
MITCAD_UNIT_TEST(browserSelectionOccurrencesTests);
