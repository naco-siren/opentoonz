// The group members of TFxAttributes before step 10g, for the
// differential test (test_tfxattributes_qt.cpp).
#pragma once

#include <QStack>

#include <string>

class LegacyFxGroups {
  QStack<int> m_groupId;
  QStack<std::wstring> m_groupName;
  int m_groupSelector = -1;

public:
  int setGroupId(int value);
  void setGroupId(int value, int position);
  int getGroupId();
  QStack<int> getGroupIdStack();
  void removeGroupId(int position);
  int removeGroupId();
  void removeFromAllGroup();
  bool isGrouped();
  bool isContainedInGroup(int groupId);
  void setGroupName(const std::wstring &name, int position = -1);
  std::wstring getGroupName(bool fromEditor);
  QStack<std::wstring> getGroupNameStack();
  int removeGroupName(bool fromEditor);
  void removeGroupName(int position = -1);
  bool editGroup();
  bool isGroupEditing();
  void closeEditingGroup(int groupId);
  int getEditingGroupId();
  std::wstring getEditingGroupName();
  void closeAllGroups();
};
