// The members of TFxAttributes that keep Qt's containers in their interface
// (step 10g of doc/nexttoonz_core_noqt.md): built with Qt only. They copy
// from and to the standard containers the attributes hold.

#include "tfxattributes.h"

#include <QList>
#include <QStack>

QStack<int> TFxAttributes::getGroupIdStack() {
  QStack<int> stack;
  for (int id : m_groupId) stack.push(id);
  return stack;
}

QStack<std::wstring> TFxAttributes::getGroupNameStack() {
  QStack<std::wstring> stack;
  for (const std::wstring &name : m_groupName) stack.push(name);
  return stack;
}

void TFxAttributes::setMotionPoints(const QList<TPointD> &motionPoints) {
  m_motionPoints.assign(motionPoints.begin(), motionPoints.end());
}

QList<TPointD> TFxAttributes::getMotionPoints() {
  QList<TPointD> points;
  for (const TPointD &p : m_motionPoints) points.append(p);
  return points;
}
