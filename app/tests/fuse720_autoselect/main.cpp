#include <QApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QPushButton>
#include <QTest>
#include <QDebug>
#include <random>
#include <algorithm>
#include "AutoselectPanel.hpp"
using namespace mitcad;
static SelectionItem item(int n, QString occurrence="O1", int hit=0) {
  return {SelectKind::Profile,"Sketch1",QString::number(n),"plane",occurrence,
          std::array<double,3>{double(hit),0.,0.}};
}
static Selection slow(const Selection& selected,const Selection& candidates) {
  Selection result=selected, handled;
  for (const auto& s:candidates){
    if(!s.isValid() || handled.contains(s)) continue;
    handled.append(s);
    if(result.contains(s)) result.removeAll(s); else result.append(s);
  }
  return result;
}
static bool exact(const Selection& a,const Selection& b) {
  if(a.size()!=b.size())return false;
  for(qsizetype i=0;i<a.size();++i)
    if(a[i]!=b[i] || a[i].geometry!=b[i].geometry || a[i].at!=b[i].at || a[i].frameAxis!=b[i].frameAxis)return false;
  return true;
}
static QJsonObject answer(int n) {
  QJsonArray all,drawn,projected,hybrid;
  for(int i=0;i<n;++i) {
    QString s=QString::number(i);
    all.append(s); if(i%5==0)all.append(s);
    if(i%3==0)drawn.append(s);else if(i%3==1)projected.append(s);else hybrid.append(s);
  }
  all.append(""); all.append(15); all.append(QJsonValue::Null);
  return {{"eligible",true},{"sketch","Sketch1"},{"all",all},{"drawn",drawn},{"projected",projected},{"hybrid",hybrid}};
}
class Witness:public QObject {
  Q_OBJECT
private slots:
  void denseToggleAndRead() {
    const int n=6000;
    auto a=answer(n);
    QElapsedTimer timer;
    timer.start(); auto decoded=AutoselectProfiles::read(a,"O1"); auto readNs=timer.nsecsElapsed();
    QCOMPARE(decoded.groups.back().size(),qsizetype(n));
    for(int i=0;i<n;++i) QCOMPARE(decoded.groups.back()[i],item(i));
    Selection selected,candidates=decoded.groups.back();
    for(int i=0;i<n;i+=2)selected.append(item(i,"O1",100+i));
    selected.append(item(1,"O2",999)); // sibling occurrence remains unrelated
    selected.append(item(2,"O1",34)); // duplicate old selected row; remove both if toggled
    candidates.append(item(1,"O1",999)); // duplicate candidate; first payload wins
    candidates.append(SelectionItem{});
    Selection proof=slow(selected,candidates);
    timer.restart(); auto result=toggleSelectionGroup(selected,candidates); auto toggleNs=timer.nsecsElapsed();
    QVERIFY(exact(proof,result));
    QCOMPARE(result.front().occurrence,QString("O2"));
    QCOMPARE(result[1].name,QString("1"));
    QCOMPARE(result[1].at->at(0),0.0); // original candidate metadata, not later duplicate
    qInfo().noquote()<<"DENSE_PROFILE_TIMINGS_NS read"<<readNs<<"toggle"<<toggleNs<<"selected"<<selected.size()<<"candidates"<<candidates.size()<<"result"<<result.size();
  }
  void exactPayloadAndOccurrence() {
    std::mt19937 rng(1748);
    for(int t=0;t<25;++t){
      Selection a,b;
      for(int i=0;i<70;++i){auto q=item(rng()%23,rng()%2?"O1":"O2",i);a.append(q);}
      for(int i=0;i<90;++i){auto q=item(rng()%23,rng()%2?"O1":"O2",100+i);if(i%11==0)q.kind=SelectKind::None;b.append(q);}
      QVERIFY(exact(slow(a,b),toggleSelectionGroup(a,b)));
    }
    Selection a={item(3,"O2",33),item(3,"O2",34),item(8,"O1",8)};
    QVERIFY(exact(a,toggleSelectionGroup(a,{})));
    QVERIFY(exact(a,toggleSelectionGroup(a,{SelectionItem{}})));
    auto r=toggleSelectionGroup(a,{item(3,"O1",7),item(3,"O1",6),item(8,"O1",1)});
    QCOMPARE(r.size(),qsizetype(3)); QCOMPARE(r[0].at->at(0),33.); QCOMPARE(r[1].at->at(0),34.); QCOMPARE(r[2].at->at(0),7.);
  }
  void actualPanel() {
    AutoselectPanel panel;
    Selection captured;
    int toggles=0;
    connect(&panel,&AutoselectPanel::toggleRequested,this,[&](const Selection& s){captured=s;++toggles;});
    panel.setActive(true);
    panel.setProfiles(AutoselectProfiles::read(answer(360),"O2"));
    auto all=panel.findChild<QPushButton*>("autoselect_all");
    QVERIFY(all); QCOMPARE(all->text(),QString("All profiles (360)"));
    QTest::mouseClick(all,Qt::LeftButton); QCOMPARE(toggles,1);
    QCOMPARE(captured.size(),qsizetype(360)); QCOMPARE(captured[0].occurrence,QString("O2"));
    panel.setActive(false);
    all->click(); QCOMPARE(toggles,1);
    panel.setProfiles(AutoselectProfiles::read(answer(13),"O1"));
    panel.setActive(true); all->click();
    QCOMPARE(toggles,2); QCOMPARE(captured.size(),qsizetype(13)); QCOMPARE(captured[0].occurrence,QString("O1"));
    QJsonObject invalid=answer(20); invalid["eligible"]=false; panel.setProfiles(AutoselectProfiles::read(invalid,"O1"));
    all->click(); QCOMPARE(toggles,2);
  }
};
QTEST_MAIN(Witness)
#include "main.moc"
