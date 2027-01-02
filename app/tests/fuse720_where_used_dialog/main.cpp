// SPDX-License-Identifier: MIT
// Compile the production dialog. Model query and application shell are fixture
// callbacks; no claim of native model integration or geometry mutation.
#include <QApplication>
#include <QComboBox>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QTreeWidget>
#include <QtTest/QTest>
#include <iostream>
#include <stdexcept>
#include <vector>
#include "../../framework/WhereUsedDialog.hpp"
#include "../../framework/ModelBusy.hpp"
#include "../../framework/Dialogs.hpp"
#include "../../framework/ModelMessages.hpp"

namespace {
int checks = 0, failures = 0;
void check(bool ok, const char* name) {
  ++checks;
  if (!ok) { ++failures; std::cerr << "FAIL: " << name << '\n'; }
}
QJsonObject use(QString owner, QString expression, QString parameter, QJsonArray via = {}) {
  return {{"owner",owner},{"kind","field"},{"field","distance"},{"slot","extent.distance"},
          {"owner_type","extrude"},{"expression",expression},{"parameter",parameter},{"via",via}};
}
int visible(QTreeWidget* tree) {
  int n=0;
  for (int i=0; i<tree->topLevelItemCount(); ++i) if (!tree->topLevelItem(i)->isHidden()) ++n;
  return n;
}
}
namespace mitcad {
const ParameterSource* parameterSourceOf(const QWidget*) { return nullptr; }
void prepareModal(QDialog*) {}
int execDialog(QDialog* d) { return d->exec(); }
QString modelMessage(const QString& text) { return text; }
QString modelMessage(const char* text) { return QString::fromUtf8(text); }
}
int main(int argc, char** argv) {
  if (argc != 2) return 2;
  const QByteArray profile(argv[1]);
  qputenv("FUSE720_UI_PROFILE", profile);
  QApplication app(argc, argv);
  std::vector<QJsonObject> queries;
  int mutations=0;
  mitcad::ParameterSource source;
  source.addParameter=[&](const QJsonObject&, QString*) { ++mutations; return false; };
  source.query=[&](const QJsonObject& q) -> QJsonObject {
    queries.push_back(q);
    const auto n=q.value("name").toString();
    if (n=="Busy") throw mitcad::ModelBusy();
    if (n=="Bad") throw std::runtime_error("fixture refused");
    QJsonArray uses;
    if (n=="Width") {
      uses={use("Cover","width / 2","width"),use("Cover","thickness + 2","thickness",{"thickness"}),
            use("Base","width * 2","width"),use("Standoff","offset + 1","offset",{"offset","height"})};
    } else if(n=="Height") uses={use("Spacer","height / 2","height")};
    return {{"kind","user"},{"expression","10 mm"},{"uses",uses}};
  };
  mitcad::WhereUsedDialog dialog(source, {"Width","Height","Unused","Busy","Bad"});
  dialog.show();
  QApplication::processEvents();
  auto* tree=dialog.findChild<QTreeWidget*>("whereUsedList");
  auto* filter=dialog.findChild<QLineEdit*>("whereUsedFilter");
  auto* reach=dialog.findChild<QComboBox*>("whereUsedReachFilter");
  auto* status=dialog.findChild<QLabel*>("whereUsedFilterStatus");
  auto* empty=dialog.findChild<QLabel*>("whereUsedEmpty");
  check(tree && empty,"production tree and empty label exist");
  if (!tree || !empty) return 1;
  check(tree->topLevelItemCount()==4 && visible(tree)==4,"complete original rows initially");
  check(queries.size()==1 && queries.front()==QJsonObject{{"query","parameter_uses"},{"name","Width"}},"exact read-only initial query");
  check(tree->topLevelItem(0)->text(0)=="Cover" && tree->topLevelItem(0)->text(2)=="width / 2","original row values/order");
  if(profile=="A") {
    check(!filter && !reach && !status,"A has no B control or extra layout");
    dialog.showParameter("Unused");
    check(tree->topLevelItemCount()==0 && empty->isVisible(),"A unused semantics unchanged");
    dialog.showParameter("Busy");
    check(tree->topLevelItemCount()==0 && empty->text().contains("computing"),"A busy semantics unchanged");
    check(mutations==0 && queries.size()==3,"A read-only query count");
  } else {
    check(filter && reach && status,"B controls exist");
    if (!filter || !reach || !status) return 1;
    check(status->text().contains("4 of 4"),"initial count");
    tree->setCurrentItem(tree->topLevelItem(0));
    filter->setFocus();
    QTest::keyClicks(filter,"cover thickness");
    check(visible(tree)==1 && !tree->topLevelItem(1)->isHidden(),"case-insensitive AND across rendered columns");
    check(tree->currentItem()==nullptr && tree->selectedItems().isEmpty(),"hidden prior selection cleared");
    check(status->text().contains("1 of 4"),"filtered count");
    QTest::keyClick(filter,Qt::Key_Return);
    check(dialog.isVisible(),"Return in search does not close dialog");
    reach->setCurrentIndex(1);
    check(visible(tree)==0 && status->text().contains("No uses match") && !empty->isVisible(),"direct no-match is not no actual uses");
    reach->setCurrentIndex(2);
    check(visible(tree)==1,"indirect metadata restores correct intersection");
    filter->clear();
    check(visible(tree)==2 && !tree->topLevelItem(3)->isHidden(),"indirect includes 2-jump chain");
    reach->setCurrentIndex(0);
    check(visible(tree)==4 && tree->topLevelItemCount()==4,"all original rows retained");
    check(queries.size()==1 && mutations==0,"editing controls never queries or mutates model");
    filter->setText("Spacer");
    dialog.showParameter("Height");
    check(visible(tree)==1 && status->text().contains("1 of 1"),"filter preserved but counts refreshed on new parameter");
    dialog.showParameter("Width");
    check(visible(tree)==0 && status->text().contains("No uses match"),"new parameter distinct no-match");
    dialog.showParameter("Unused");
    check(tree->topLevelItemCount()==0 && empty->isVisible() && empty->text().contains("Nothing"),"genuine no-use answer stays distinct");
    dialog.showParameter("Busy");
    check(tree->topLevelItemCount()==0 && empty->text().contains("computing") && !status->isVisible(),"busy clears prior counts");
    filter->setText("cover");
    check(!status->isVisible() && empty->text().contains("computing"),"filter cannot convert failed query into empty result");
    dialog.showParameter("Bad");
    check(!status->isVisible() && empty->text().contains("fixture refused"),"error stays distinct");
    dialog.showParameter("Width");
    check(visible(tree)==2 && status->text().contains("2 of 4") && !empty->isVisible(),"recovery displays fresh result");
    filter->clear();
    check(visible(tree)==4 && queries.size()==7 && mutations==0,"clear restores all rows without extra queries");
  }
  std::cout << profile.constData() << " " << (checks-failures) << "/" << checks << " native Qt widget checks\n";
  return failures ? 1 : 0;
}
