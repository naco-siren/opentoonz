// The group members of TFxAttributes before step 10g of
// doc/nexttoonz_core_noqt.md (QStack), for the differential test
// (test_tfxattributes_qt.cpp). Renamed, otherwise as they were.

#include "legacy_tfxattributes.h"

#include <cassert>

int LegacyFxGroups::setGroupId(int value) {
  m_groupSelector++;
  m_groupId.insert(m_groupSelector, value);
  return m_groupSelector;
}

//----------------------------------------------------------------------

void LegacyFxGroups::setGroupId(int value, int position) {
  assert(position >= 0 && position <= m_groupId.size());
  m_groupId.insert(position, value);
  if (m_groupSelector + 1 >= position) m_groupSelector++;
}

//----------------------------------------------------------------------

int LegacyFxGroups::getGroupId() {
  return m_groupId.isEmpty() || m_groupSelector < 0 ||
                 m_groupSelector >= m_groupId.size()
             ? 0
             : m_groupId[m_groupSelector];
}

//----------------------------------------------------------------------

QStack<int> LegacyFxGroups::getGroupIdStack() { return m_groupId; }

//----------------------------------------------------------------------

void LegacyFxGroups::removeGroupId(int position) {
  if (!isGrouped()) return;
  assert(position >= 0 && position <= m_groupId.size());
  m_groupId.remove(position);
  if (m_groupSelector + 1 >= position && m_groupSelector > -1)
    m_groupSelector--;
}

//----------------------------------------------------------------------

int LegacyFxGroups::removeGroupId() {
  m_groupId.remove(m_groupSelector);
  if (m_groupSelector > -1) m_groupSelector--;
  return m_groupSelector + 1;
}

//----------------------------------------------------------------------

bool LegacyFxGroups::isGrouped() { return !m_groupId.isEmpty(); }

//----------------------------------------------------------------------

bool LegacyFxGroups::isContainedInGroup(int groupId) {
  return m_groupId.contains(groupId);
}

//----------------------------------------------------------------------

void LegacyFxGroups::setGroupName(const std::wstring &name, int position) {
  int groupSelector = position < 0 ? m_groupSelector : position;
  assert(groupSelector >= 0 && groupSelector <= m_groupName.size());
  m_groupName.insert(groupSelector, name);
}

//----------------------------------------------------------------------

std::wstring LegacyFxGroups::getGroupName(bool fromEditor) {
  int groupSelector = fromEditor ? m_groupSelector + 1 : m_groupSelector;
  return m_groupName.isEmpty() || groupSelector < 0 ||
                 groupSelector >= m_groupName.size()
             ? L""
             : m_groupName[groupSelector];
}

//----------------------------------------------------------------------

QStack<std::wstring> LegacyFxGroups::getGroupNameStack() { return m_groupName; }

//----------------------------------------------------------------------

int LegacyFxGroups::removeGroupName(bool fromEditor) {
  int groupSelector = fromEditor ? m_groupSelector + 1 : m_groupSelector;
  if (!isGrouped()) return -1;
  assert(groupSelector >= 0 && groupSelector <= m_groupName.size());
  m_groupName.remove(groupSelector);
  return groupSelector;
}

//----------------------------------------------------------------------

void LegacyFxGroups::removeGroupName(int position) {
  int groupSelector = position < 0 ? m_groupSelector : position;
  assert(groupSelector >= 0 && groupSelector <= m_groupName.size());
  m_groupName.remove(groupSelector);
}

//----------------------------------------------------------------------

bool LegacyFxGroups::editGroup() {
  return (m_groupSelector < 0) ? false : (--m_groupSelector, true);
}

//----------------------------------------------------------------------

bool LegacyFxGroups::isGroupEditing() {
  return isGrouped() && (m_groupSelector == -1);
}

//----------------------------------------------------------------------

void LegacyFxGroups::closeEditingGroup(int groupId) {
  if (!m_groupId.contains(groupId)) return;
  m_groupSelector = 0;
  while (m_groupId[m_groupSelector] != groupId &&
         m_groupSelector < m_groupId.size())
    m_groupSelector++;
}

//----------------------------------------------------------------------

int LegacyFxGroups::getEditingGroupId() {
  if (!isGrouped() || m_groupSelector + 1 >= m_groupId.size()) return -1;
  return m_groupId[m_groupSelector + 1];
}

//----------------------------------------------------------------------

std::wstring LegacyFxGroups::getEditingGroupName() {
  if (!isGrouped() || m_groupSelector + 1 >= m_groupName.size()) return L"";
  return m_groupName[m_groupSelector + 1];
}

//-----------------------------------------------------------------------------

void LegacyFxGroups::removeFromAllGroup() {
  m_groupId.clear();
  m_groupName.clear();
  m_groupSelector = -1;
}

//-----------------------------------------------------------------------------

void LegacyFxGroups::closeAllGroups() {
  if (isGroupEditing()) m_groupSelector = m_groupId.size() - 1;
}
