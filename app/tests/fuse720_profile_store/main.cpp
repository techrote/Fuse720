// SPDX-License-Identifier: MIT
// Real Qt Core, actual CommandLayoutStore + shipped resource, independent
// process launches. No native geometry/model dependency or user settings.
#include "../../framework/CommandLayout.hpp"
#include "../../framework/Fuse720WorkspacePreferences.hpp"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <cstdio>

using namespace mitcad;
using namespace mitcad::fuse720;
namespace {
int count = 0, failures = 0;
void check(bool okay, const char* what) {
  ++count;
  if (!okay) { ++failures; std::fprintf(stderr,"FAIL %s\n",what); }
}
const QString solid = QStringLiteral("SOLID"), place = QStringLiteral("SOLID/CREATE"), loft = QStringLiteral("solid.loft");
const QString keyA = QString::fromLatin1(layoutSettingsKey(WorkspaceProfile::A));
const QString keyB = QString::fromLatin1(layoutSettingsKey(WorkspaceProfile::B));
const QString pinA = QString::fromLatin1(legacyPinsGroup(WorkspaceProfile::A))+QStringLiteral("/SOLID");
const QString pinB = QString::fromLatin1(legacyPinsGroup(WorkspaceProfile::B))+QStringLiteral("/SOLID");
void settingsPath(const QString& path) {
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,path);
  QSettings::setPath(QSettings::IniFormat,QSettings::SystemScope,path+QStringLiteral("/system"));
  QCoreApplication::setOrganizationName(QStringLiteral("Fuse720SyntheticTest"));
  QCoreApplication::setApplicationName(QStringLiteral("profile-store"));
}
bool button(const CommandLayout& layout,const QString& id) {
  const auto* entries = layout.entries(place);
  if (entries != nullptr) for (const auto& entry : *entries) if (entry.id == id) return entry.button;
  check(false,"known test command missing"); return false;
}
void realDefaults(const CommandLayout& actual,WorkspaceProfile profile) {
  QFile file(QStringLiteral(":/layout/default.json"));
  check(file.open(QIODevice::ReadOnly),"actual resource available");
  QString error;
  const auto baseline=CommandLayout::fromJson(QJsonDocument::fromJson(file.readAll()).object(),&error);
  check(error.isEmpty(),"actual baseline resource parsed");
  auto normalized=actual;
  int entries=0, changed=0;
  check(normalized.tabs.size()==baseline.tabs.size(),"same tab count");
  for (std::size_t i=0;i<baseline.tabs.size() && i<normalized.tabs.size();++i) {
    auto& tab=normalized.tabs[i]; const auto& a=baseline.tabs[i];
    check(tab.key==a.key && tab.groups.size()==a.groups.size(),"same tab identity and groups");
    for (std::size_t j=0;j<a.groups.size() && j<tab.groups.size();++j) {
      auto& group=tab.groups[j]; const auto& g=a.groups[j];
      check(group.key==g.key && group.entries.size()==g.entries.size(),"same group identity and entries");
      for (std::size_t k=0;k<g.entries.size() && k<group.entries.size();++k) {
        auto& item=group.entries[k]; const auto& old=g.entries[k];
        if (item.kind!=LayoutEntry::Kind::Command || old.kind!=LayoutEntry::Kind::Command) continue;
        ++entries;
        check(item.id==old.id && item.button==profileButton(profile,tab.key.toStdString(),group.key.toStdString(),old.id.toStdString(),old.button),"exact top-level command and button policy");
        if(item.button!=old.button) ++changed;
        item.button=old.button;
      }
    }
  }
  check(entries>1000,"real layout cardinality");
  check(changed==(profile==WorkspaceProfile::B?6:0),"exact changed buttons");
  check(normalized.toJson()==baseline.toJson(),"all other layout content identical");
}
void child(const QString& mode) {
  const auto active=activeWorkspaceProfile();
  const bool b=mode.startsWith(QLatin1Char('B'));
  check(active==(b?WorkspaceProfile::B:WorkspaceProfile::A),"active profile matches process launch");
  check(savedWorkspaceProfile()==WorkspaceProfile::B,"launch override did not overwrite saved B");
  CommandLayoutStore store;
  realDefaults(store.defaults(),active);
  check(CommandLayoutStore::settingsKey()==(b?keyB:keyA),"store key binds launch profile");
  if (mode==QStringLiteral("Awrite") || mode==QStringLiteral("Bwrite")) {
    check(store.pins(solid)==QStringList{b?QStringLiteral("solid.combine"):loft},"only own legacy pin migrated");
    check(!QSettings().contains(b?pinB:pinA),"own legacy group retired");
    check(!b ? QSettings().contains(pinB) : !QSettings().contains(pinA),"other legacy group untouched");
    auto layer=store.userLayer();
    layer.setButtonShown(store.defaults(),place,loft,!b);
    store.setUserLayer(layer);
    store.setPins(solid,{b?QStringLiteral("solid.split_body"):QStringLiteral("solid.sweep")});
    check(button(store.layout(),loft)==!b,"own custom button applied");
    // Real next-launch preference change must not redirect an existing store.
    saveWorkspaceProfile(b?WorkspaceProfile::A:WorkspaceProfile::B);
    check(activeWorkspaceProfile()==active,"active profile frozen over preference change");
    CommandLayoutStore still;
    check(still.pins(solid)==store.pins(solid) && button(still.layout(),loft)==!b,"second window reads same active layout");
    saveWorkspaceProfile(WorkspaceProfile::B);
  } else if (mode==QStringLiteral("Aread") || mode==QStringLiteral("Breset")) {
    check(store.pins(solid)==QStringList{b?QStringLiteral("solid.split_body"):QStringLiteral("solid.sweep")},"own saved pins persisted across processes");
    check(button(store.layout(),loft)==!b,"own saved button persisted across processes");
    if(b) {
      const auto previous=QSettings().value(keyA);
      store.restoreDefault();
      check(store.pinTabs().isEmpty() && button(store.layout(),loft),"reset B to own defaults");
      check(!QSettings().contains(keyB) && QSettings().value(keyA)==previous,"reset B preserves A bytes");
    }
  } else if(mode==QStringLiteral("Bmalformed")) {
    check(!store.notice().isEmpty() && store.pinTabs().isEmpty() && button(store.layout(),loft),"malformed B falls back to B defaults");
    check(QSettings().value(keyB).toString()==QStringLiteral("not-json"),"malformed source retained for recovery");
  }
  QSettings settings; settings.sync(); check(settings.status()==QSettings::NoError,"INI sync succeeds");
}
bool launch(const QString& path,const QString& mode,const QString& overrideName) {
  QProcess process;
  auto env=QProcessEnvironment::systemEnvironment();
  env.remove(QStringLiteral("FUSE720_UI_PROFILE"));
  if(!overrideName.isEmpty()) env.insert(QStringLiteral("FUSE720_UI_PROFILE"),overrideName);
  process.setProcessEnvironment(env);
  process.start(QCoreApplication::applicationFilePath(),{QStringLiteral("child"),path,mode});
  if(!process.waitForStarted(10000) || !process.waitForFinished(30000)) {
    process.kill(); process.waitForFinished(); return false;
  }
  const auto output=process.readAllStandardOutput(), errors=process.readAllStandardError();
  std::printf("%s",output.constData());
  if(process.exitCode()!=0) std::fprintf(stderr,"%s",errors.constData());
  return process.exitStatus()==QProcess::NormalExit && process.exitCode()==0;
}
}
int main(int argc,char** argv) {
  QCoreApplication app(argc,argv);
  if(app.arguments().size()==4 && app.arguments().at(1)==QStringLiteral("child")) {
    settingsPath(app.arguments().at(2)); child(app.arguments().at(3));
    std::printf("%s: %d/%d checks passed\n",app.arguments().at(3).toUtf8().constData(),count-failures,count);
    return failures?1:0;
  }
  QTemporaryDir temp;
  if(!temp.isValid()) return 2;
  settingsPath(temp.path());
  { QSettings s; saveWorkspaceProfile(s,WorkspaceProfile::B); s.setValue(pinA,QStringList{loft}); s.setValue(pinB,QStringList{QStringLiteral("solid.combine")}); s.sync(); }
  check(launch(temp.path(),QStringLiteral("Awrite"),QStringLiteral("A")),"A explicit process");
  const auto a=QSettings().value(keyA);
  check(a.isValid() && QSettings().contains(pinB),"A persisted; B untouched");
  check(launch(temp.path(),QStringLiteral("Bwrite"),QString()),"B saved process");
  check(QSettings().value(keyA)==a && QSettings().contains(keyB),"B persisted; A byte-identical");
  check(launch(temp.path(),QStringLiteral("Aread"),QStringLiteral("C")),"undefined C falls back to A only");
  check(launch(temp.path(),QStringLiteral("Breset"),QStringLiteral("B")),"B explicit reset process");
  check(QSettings().value(keyA)==a && !QSettings().contains(keyB),"B restore preserved A");
  {QSettings s; s.setValue(keyB,QStringLiteral("not-json")); s.sync();}
  check(launch(temp.path(),QStringLiteral("Bmalformed"),QString()),"B malformed-data process");
  check(launch(temp.path(),QStringLiteral("Aread"),QStringLiteral("A")),"A recovery process");
  check(QSettings().value(keyA)==a && savedWorkspaceProfile()==WorkspaceProfile::B,"A unchanged; B preference retained");
  std::printf("parent: %d/%d process checks passed\n",count-failures,count);
  return failures?1:0;
}
