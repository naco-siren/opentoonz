// The group stack of TFxAttributes against its code before step 10g of
// doc/nexttoonz_core_noqt.md (legacy/legacy_tfxattributes.cpp, QStack):
// random sequences of the operations, within their preconditions, and after
// each one the same stacks and answers; also the QStack/QList members the
// interface keeps, and the motion points.

#include <gtest/gtest.h>

#include "tfxattributes.h"
#include "legacy/legacy_tfxattributes.h"

#include <QList>
#include <QStack>

#include <random>

namespace {

void expectSame(TFxAttributes &a, LegacyFxGroups &b) {
  QStack<int> ids = b.getGroupIdStack();
  ASSERT_EQ(a.groupIds().size(), size_t(ids.size()));
  for (int i = 0; i < ids.size(); ++i) EXPECT_EQ(a.groupIds()[i], ids[i]);
  EXPECT_EQ(a.getGroupIdStack(), ids);
  QStack<std::wstring> names = b.getGroupNameStack();
  ASSERT_EQ(a.groupNames().size(), size_t(names.size()));
  for (int i = 0; i < names.size(); ++i)
    EXPECT_EQ(a.groupNames()[i], names[i]);
  EXPECT_EQ(a.getGroupNameStack(), names);
  EXPECT_EQ(a.getGroupId(), b.getGroupId());
  EXPECT_EQ(a.isGrouped(), b.isGrouped());
  EXPECT_EQ(a.isGroupEditing(), b.isGroupEditing());
  EXPECT_EQ(a.getEditingGroupId(), b.getEditingGroupId());
  EXPECT_EQ(a.getEditingGroupName(), b.getEditingGroupName());
  EXPECT_EQ(a.getGroupName(false), b.getGroupName(false));
  EXPECT_EQ(a.getGroupName(true), b.getGroupName(true));
  for (int id = 0; id < 8; ++id)
    EXPECT_EQ(a.isContainedInGroup(id), b.isContainedInGroup(id));
}

}  // namespace

TEST(FxAttributesQt, GroupStackAsBefore) {
  std::mt19937 rng(1125);
  for (int run = 0; run < 200; ++run) {
    TFxAttributes a;
    LegacyFxGroups b;
    int nextId = 1;
    for (int step = 0; step < 30; ++step) {
      SCOPED_TRACE("run " + std::to_string(run) + " step " +
                   std::to_string(step));
      int size = int(a.groupIds().size());
      // the operations as the callers use them: ids and names together,
      // within the preconditions the code relies on (an index past the end
      // is undefined in both versions)
      switch (rng() % 8) {
      case 0: {  // group: an id and its name, at the selector
        int id = nextId++ % 7 + 1;
        EXPECT_EQ(a.setGroupId(id), b.setGroupId(id));
        std::wstring name = L"g" + std::to_wstring(id);
        a.setGroupName(name);
        b.setGroupName(name);
        break;
      }
      case 1: {  // insert an id and its name at a position
        int pos = int(rng() % (size + 1));
        int id  = nextId++ % 7 + 1;
        a.setGroupId(id, pos);
        b.setGroupId(id, pos);
        a.setGroupName(L"p" + std::to_wstring(id), pos);
        b.setGroupName(L"p" + std::to_wstring(id), pos);
        break;
      }
      case 2:  // remove an id and its name at a position
        if (size > 0) {
          int pos = int(rng() % size);
          a.removeGroupId(pos);
          b.removeGroupId(pos);
          a.removeGroupName(pos);
          b.removeGroupName(pos);
        }
        break;
      case 3:  // remove the selected group (name first, at the selector)
        if (size > 0 && a.getGroupId() != 0) {
          EXPECT_EQ(a.removeGroupName(false), b.removeGroupName(false));
          EXPECT_EQ(a.removeGroupId(), b.removeGroupId());
        }
        break;
      case 4:
        EXPECT_EQ(a.editGroup(), b.editGroup());
        break;
      case 5:
        a.closeAllGroups();
        b.closeAllGroups();
        break;
      case 6:  // close the editing of a group it is in
        if (size > 0) {
          int id = a.groupIds()[rng() % size];
          a.closeEditingGroup(id);
          b.closeEditingGroup(id);
        }
        break;
      case 7:
        if (rng() % 4 == 0) {
          a.removeFromAllGroup();
          b.removeFromAllGroup();
        }
        break;
      }
      expectSame(a, b);
      if (HasFailure()) return;
    }
  }
}

TEST(FxAttributesQt, MotionPointsBothWays) {
  TFxAttributes a;
  QList<TPointD> points;
  points << TPointD(1, 2) << TPointD(3, 4);
  a.setMotionPoints(points);
  EXPECT_EQ(a.getMotionPoints(), points);
  ASSERT_EQ(a.motionPoints().size(), 2u);
  EXPECT_EQ(a.motionPoints()[1], TPointD(3, 4));
  a.setMotionPoints(std::vector<TPointD>{TPointD(5, 6)});
  ASSERT_EQ(a.getMotionPoints().size(), 1);
  EXPECT_EQ(a.getMotionPoints().front(), TPointD(5, 6));
}
