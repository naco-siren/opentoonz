// The members of TStageObject that keep Qt's containers in their interface
// (step 17b of doc/nexttoonz_core_noqt.md, as tnzbase's tfxattributes_qt.cpp
// in step 10g): built with Qt only. They copy the standard containers the
// object holds.

#include "toonz/tstageobject.h"

#include <QStack>

QStack<int> TStageObject::getGroupIdStack() {
  QStack<int> stack;
  for (int id : m_groupId) stack.push(id);
  return stack;
}

QStack<std::wstring> TStageObject::getGroupNameStack() {
  QStack<std::wstring> stack;
  for (const std::wstring &name : m_groupName) stack.push(name);
  return stack;
}
