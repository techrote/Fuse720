// SPDX-License-Identifier: MIT
#include "../../framework/Fuse720MoveTargetSearch.hpp"

#include <QApplication>
#include <QDialog>
#include <QPushButton>
#include <QJsonObject>
#include <QTreeWidget>
#include <iostream>

using namespace mitcad::fuse720;
constexpr int reasonRole = Qt::UserRole + 1;
int checks = 0;
int failures = 0;
void check(bool ok, const char* what) {
  ++checks;
  if (!ok) {
    ++failures;
    std::cerr << "FAIL: " << what << '\n';
  }
}

QTreeWidgetItem* node(QTreeWidgetItem* parent, QString name, QString path, bool eligible) {
  auto* item = new QTreeWidgetItem(parent);
  item->setText(0, name);
  item->setText(1, path);
  item->setData(0, Qt::UserRole, QJsonObject{{"name",name},{"path",path},{"eligible",eligible}});
  return item;
}
QTreeWidgetItem* reason(QTreeWidgetItem* parent) {
  auto* item = new QTreeWidgetItem(parent);
  item->setText(1, "Cannot move into itself.");
  item->setData(0,reasonRole,true);
  item->setFlags(Qt::ItemNeverHasChildren);
  return item;
}
int main(int argc, char** argv) {
  QApplication app(argc,argv);
  check(!moveTargetSearchEnabled(WorkspaceProfile::A),"A excludes");
  check(moveTargetSearchEnabled(WorkspaceProfile::B),"B includes");
  check(!moveTargetSearchEnabled(workspaceProfile("C")),"undefined C falls back A");
  QTreeWidget tree;
  tree.setColumnCount(2);
  tree.setSelectionMode(QAbstractItemView::SingleSelection);
  auto* root=node(tree.invisibleRootItem(),"Assembly","/",true);
  auto* cover=node(root,"Cover","/Cover",true);
  auto* base=node(root,"Base","/Base",false);
  auto* why=reason(base);
  auto* seal=node(base,"Seam <A>","/Base/Seal",true);
  auto* boss=node(base,"Boss","/Base/Boss",true);
  const auto baseRecord=base->data(0,Qt::UserRole);
  const auto reasonFlags=why->flags();
  tree.expandAll();
  tree.setCurrentItem(cover);
  int signalCount=0;
  QObject::connect(&tree,&QTreeWidget::currentItemChanged,[&]{++signalCount;});
  auto r=filterMoveTargets(tree,"  sEaM  ",reasonRole);
  check(r.matches==1 && r.total==5,"trimmed case-insensitive direct match count");
  check(!seal->isHidden() && !base->isHidden() && !root->isHidden(),"hierarchy ancestors retained");
  check(cover->isHidden() && boss->isHidden(),"sibling nonmatches hidden");
  check(!why->isHidden(),"unavailable context retains reason");
  check(base->data(0,Qt::UserRole)==baseRecord && why->flags()==reasonFlags,"eligibility and reason unchanged");
  check(r.selectionChanged && !tree.currentItem() && tree.selectedItems().isEmpty(),"excluded selection cleared");
  check(signalCount==0,"filter does not auto-trigger model query signals");
  tree.setCurrentItem(seal);
  r=filterMoveTargets(tree,"<A>",reasonRole);
  check(r.matches==1 && !r.selectionChanged && tree.currentItem()==seal,"literal input retains selected direct match");
  tree.setCurrentItem(base);
  r=filterMoveTargets(tree,"seam",reasonRole);
  check(r.selectionChanged && !tree.currentItem() && !base->isHidden(),"context selection cannot remain implicit");
  r=filterMoveTargets(tree,"/base",reasonRole);
  check(r.matches==3 && !seal->isHidden() && !boss->isHidden(),"full-path search includes direct path matches");
  check(!tree.currentItem(),"not automatically selected");
  r=filterMoveTargets(tree,"Cannot move",reasonRole);
  check(r.matches==0 && root->isHidden() && why->isHidden(),"reason text never acts as destination");
  r=filterMoveTargets(tree,"[",reasonRole);
  check(r.matches==0,"literal invalid regex treated as text");
  r=filterMoveTargets(tree," ",reasonRole);
  check(r.matches==5 && !root->isHidden() && !cover->isHidden() && !boss->isHidden() && !why->isHidden(),"clear restores all");
  check(!r.selectionChanged && !tree.currentItem(),"clear does not select");
  check(root->childCount()==2 && root->child(0)==cover && root->child(1)==base,"original hierarchy/order remains");
  check(base->childCount()==3 && base->child(0)==why && base->child(1)==seal && base->child(2)==boss,"reason and children remain ordered");
  QDialog dialog;
  MoveTargetSearchEdit editor(&dialog);
  QPushButton defaultMove(&dialog);
  defaultMove.setDefault(true);
  int activated=0;
  QObject::connect(&defaultMove,&QPushButton::clicked,[&]{++activated;});
  for (int key : {Qt::Key_Return, Qt::Key_Enter}) {
    QKeyEvent enter(QEvent::KeyPress,key,Qt::NoModifier);
    enter.ignore();
    QApplication::sendEvent(&editor,&enter);
    check(enter.isAccepted() && activated==0,"Return in search cannot activate Move");
  }
  QKeyEvent textKey(QEvent::KeyPress,Qt::Key_X,Qt::NoModifier,"x");
  QApplication::sendEvent(&editor,&textKey);
  check(editor.text()=="x","ordinary search text remains editable");
  QTreeWidget empty;
  r=filterMoveTargets(empty,"x",reasonRole);
  check(r.total==0 && r.matches==0 && !r.selectionChanged,"empty report safe");
  std::cout << (checks-failures) << "/" << checks << " checks passed\n";
  return failures ? 1 : 0;
}
