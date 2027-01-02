// SPDX-License-Identifier: MIT
// Native Qt Core command reachability/search witness, independent of the model.
#include "../../framework/CommandLayout.hpp"
#include "../../framework/CommandSearchRank.hpp"
#include "../../framework/Fuse720WorkspacePreferences.hpp"
#include <QCoreApplication>
#include <QSettings>
#include <QTemporaryDir>
#include <QElapsedTimer>
#include <cstdio>
using namespace mitcad;
using namespace mitcad::fuse720;
namespace {
int checks=0, failures=0;
void check(bool value,const char* name) {
  ++checks;
  if(!value) { ++failures; std::fprintf(stderr,"FAIL: %s\n",name); }
}
}
int main(int argc,char** argv) {
  QCoreApplication app(argc,argv);
  QTemporaryDir dir;
  if(!dir.isValid() || argc!=2) return 2;
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,dir.path());
  QSettings::setPath(QSettings::IniFormat,QSettings::SystemScope,dir.path()+"/system");
  app.setOrganizationName("Fuse720SyntheticTest"); app.setApplicationName("command-routes");
  const bool b=QString::fromLocal8Bit(argv[1])=="B";
  check(activeWorkspaceProfile()==(b?WorkspaceProfile::B:WorkspaceProfile::A),"active launch policy");
  CommandLayoutStore store;
  const auto& layout=store.layout();
  search::PlaceCaptions captions{[](const QString& k){return k;},[](const QString& k){return k;},"Menu bar","No toolbar place"};
  QElapsedTimer timer; timer.start();
  const auto lines=search::placeLines(layout,captions);
  qint64 indexed=timer.nsecsElapsed();
  auto ids=layout.placedCommands();
  check(ids.size()>800,"actual layout command cardinality");
  timer.restart();
  for(const auto& id:ids) {
    check(lines.value(id,captions.nowhere)==search::placeLine(layout,id,captions),"cached vs individual place lookup");
  }
  qint64 individual=timer.nsecsElapsed();
  const QString create="SOLID/CREATE", modify="SOLID/MODIFY";
  const QString loft="solid.loft", revolve="solid.revolve", sweep="solid.sweep", split="solid.split_body", combine="solid.combine", knurl="solid.knurl";
  const std::vector<search::Candidate> commands{
    {loft,"Loft","Loft",search::withOtherNames(loft,{})},
    {revolve,"Revolve","Revolve",search::withOtherNames(revolve,{})},
    {sweep,"Sweep","Sweep",search::withOtherNames(sweep,{})},
    {split,"Split Body","Split Body",search::withOtherNames(split,{})},
    {combine,"Combine","Combine",search::withOtherNames(combine,{})},
    {knurl,"Knurl","Knurl",search::withOtherNames(knurl,{})}
  };
  for(const auto& cmd:commands) {
    const auto home=layout.home(cmd.id);
    const auto r=search::list(commands,search::normalizedText(cmd.shown));
    check(!home.isEmpty() && lines.value(cmd.id).contains("SOLID"),"real command route remains present");
    check(r.current==0 && !r.rows.empty() && commands.at(r.rows.front()).id==cmd.id,"exact search chooses same command ID");
  }
  check(layout.hasButton(create,loft)==b && layout.hasButton(create,sweep)==b &&
        layout.hasButton(create,revolve)!=b && layout.hasButton(modify,split)==b &&
        layout.hasButton(modify,combine)==b && layout.hasButton(modify,knurl)!=b,"profile B presentation differs only as intended");
  const int loads=CommandLayoutStore::loadCount();
  int changes=0;
  QObject::connect(&store,&CommandLayoutStore::changed,[&]{++changes;});
  store.setPins("SOLID",{loft,split});
  check(changes==0 && CommandLayoutStore::loadCount()==loads,"pin edits do not trigger command-layout reload");
  // Move an actual command to another actual group, then consult production search.
  auto layer=store.userLayer();
  layer.move(create,modify,loft);
  store.setUserLayer(layer);
  check(changes==1,"move publishes one layout change");
  const auto moved=search::placeLines(store.layout(),captions);
  std::printf("moved home=%s line=%s\n",store.layout().home(loft).group.toUtf8().constData(),moved.value(loft).toUtf8().constData());
  check(store.layout().home(loft).group=="MODIFY" && moved.value(loft)==(QStringLiteral("SOLID ")+QChar(0x203a)+QStringLiteral(" MODIFY")),"search follows actual move");
  check(store.defaultHome(loft).group=="CREATE","canonical command identity remains baseline");
  check(search::list(commands,"loft").current==0,"search remains actionable after move");
  // Availability policy removes toolbar locations but retains the stored layout.
  store.setWithheld({loft});
  const auto withheld=search::placeLines(store.layout(),captions);
  check(!withheld.contains(loft) && store.defaultHome(loft).group=="CREATE","withheld route removed without forgetting home");
  store.setWithheld({});
  check(search::placeLines(store.layout(),captions).value(loft)==moved.value(loft),"availability restoration preserves user layout");
  store.restoreDefault();
  check(search::placeLines(store.layout(),captions)==lines,"restore returns exact real search index");
  check(QSettings().status()==QSettings::NoError,"private settings valid");
  std::printf("%s: %d/%d checks, %lld placed commands, %lld indexed ns versus %lld individual ns\n",argv[1],checks-failures,checks,
      static_cast<long long>(ids.size()),static_cast<long long>(indexed),static_cast<long long>(individual));
  return failures?1:0;
}
