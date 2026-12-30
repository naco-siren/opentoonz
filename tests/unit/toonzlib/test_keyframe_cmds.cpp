// The commands on keyframes without Qt (step 10 of
// doc/nexttoonz_phase3_canvas.md): TKeyframeCmd and the data they copy. What
// the application does with them is pinned in the running application
// (tools/appdrive).

#include "xsheet_cmds_env.h"

#include "tdoubleparam.h"
#include "toonz/keyframedatacore.h"
#include "toonz/preferences.h"
#include "toonz/tkeyframecmd.h"
#include "toonz/txsheetexpr.h"
#include "toonz/tstageobject.h"

namespace {

class KeyframeCmds : public XsheetCmds {
protected:
  void SetUp() override {
    XsheetCmds::SetUp();
    for (int c = 0; c < 3; ++c) put(c, "a1 a2 a3 a4 a5 a6 a7 a8 a9 a10");
  }

  TStageObject *object(int col) const {
    return m_xsh->getStageObject(TStageObjectId::ColumnId(col));
  }

  // the key's x, to tell one from another
  void key(int col, int row, double x) {
    object(col)->setKeyframeWithoutUndo(row);
    TDoubleParam *param = object(col)->getParam(TStageObject::T_X);
    TDoubleKeyframe k   = param->getKeyframeAt(row);
    k.m_value           = x;
    param->setKeyframe(k);
  }

  // "0:1 4:2": row and x
  std::string keys(int col) const {
    TStageObject::KeyframeMap map;
    object(col)->getKeyframes(map);
    std::string s;
    for (const auto &k : map) {
      if (!s.empty()) s += ' ';
      const double x =
          object(col)->getParam(TStageObject::T_X)->getValue(k.first);
      s += std::to_string(k.first) + ":" + std::to_string((int)std::lround(x));
    }
    return s;
  }

  TDoubleKeyframe::Type type(int col, int row) const {
    return object(col)->getParam(TStageObject::T_X)->getKeyframeAt(row).m_type;
  }
};

}  // namespace

typedef TKeyframeCmd::Positions Positions;

//-----------------------------------------------------------------------------

TEST_F(KeyframeCmds, AKeyIsSetAndTakenAway) {
  EXPECT_TRUE(TKeyframeCmd::toggleKeyframe(3, 0, m_ctx));
  EXPECT_EQ(keys(0), "3:0");
  EXPECT_TRUE(object(0)->isFullKeyframe(3));
  EXPECT_EQ(history(), "Set Keyframe   Col1 at frame 4");
  undo();
  EXPECT_EQ(keys(0), "");
  redo();
  EXPECT_EQ(keys(0), "3:0");

  EXPECT_TRUE(TKeyframeCmd::toggleKeyframe(3, 0, m_ctx));
  EXPECT_EQ(keys(0), "");
  undo();
  EXPECT_EQ(keys(0), "3:0");
}

TEST_F(KeyframeCmds, ALockedColumnKeepsItsKeys) {
  key(0, 2, 1);
  key(1, 2, 1);
  m_xsh->getColumn(0)->lock(true);
  EXPECT_TRUE(TKeyframeCmd::deleteKeyframes({{2, 0}, {2, 1}},
                                            TKeyframeCmd::Rows(), m_ctx));
  EXPECT_EQ(keys(0), "2:1");
  EXPECT_EQ(keys(1), "");
  TKeyframeCmd::shiftKeyframesFrom(0, 0, 0, 2, m_ctx);
  EXPECT_EQ(keys(0), "2:1");

  Positions positions = {{2, 0}, {2, 1}};
  TKeyframeCmd::removeLockedColumns(positions, m_xsh);
  EXPECT_EQ(positions, (Positions{{2, 1}}));
}

TEST_F(KeyframeCmds, KeysOfSeveralColumns) {
  key(1, 4, 7);
  // nothing is drawn in column 3
  TKeyframeCmd::insertKeyframes(4, {0, 1, 2, 3}, m_ctx);
  EXPECT_EQ(keys(0), "4:0");
  EXPECT_EQ(keys(1), "4:7");
  EXPECT_EQ(keys(2), "4:0");
  EXPECT_EQ(keys(3), "");
  EXPECT_EQ(history(), "Insert Multiple Keys  at Frame 5");
  undo();
  EXPECT_EQ(keys(0), "");
  EXPECT_EQ(keys(1), "4:7");

  TKeyframeCmd::removeKeyframes(4, {0, 1, 2}, m_ctx);
  EXPECT_EQ(keys(1), "");
  EXPECT_EQ(history(), "Remove Multiple Keys  at Frame 5");
  undo();
  EXPECT_EQ(keys(1), "4:7");

  // nothing to remove: nothing in the history
  const int count = TUndoManager::manager()->getHistoryCount();
  TKeyframeCmd::removeKeyframes(8, {0, 1, 2}, m_ctx);
  EXPECT_EQ(TUndoManager::manager()->getHistoryCount(), count);
}

//-----------------------------------------------------------------------------

TEST_F(KeyframeCmds, KeysArePastedWithTheRowsTheyTake) {
  key(0, 0, 1);
  key(0, 2, 2);
  key(1, 1, 5);
  key(1, 4, 6);
  TKeyframeDataCore data;
  data.setKeyframes({{0, 0}, {2, 0}}, m_xsh);

  Positions positions = {{3, 1}};
  EXPECT_TRUE(
      TKeyframeCmd::pasteKeyframes(data, positions, {3, 5, 1, 1}, m_ctx));
  EXPECT_EQ(keys(1), "1:5 3:1 5:2 7:6");
  EXPECT_EQ(positions, (Positions{{3, 1}, {5, 1}}));
  EXPECT_EQ(history(), "Paste Key Frames");
  undo();
  EXPECT_EQ(keys(1), "1:5 4:6");
  redo();
  EXPECT_EQ(keys(1), "1:5 3:1 5:2 7:6");
  undo();

  // without moving the ones that are there
  positions = {{3, 1}};
  EXPECT_TRUE(TKeyframeCmd::pasteKeyframes(data, positions,
                                           TKeyframeCmd::Rows(), m_ctx));
  EXPECT_EQ(keys(1), "1:5 3:1 4:6 5:2");
}

// The keys at both ends of the pasted ones get the preference's interpolation
// to the ones that are outside; it was the first one alone, and only in the
// first column.
TEST_F(KeyframeCmds, PastedKeysAreInterpolatedToTheOthers) {
  const auto preferred =
      TDoubleKeyframe::Type(Preferences::instance()->getKeyframeType());
  const auto other = preferred == TDoubleKeyframe::Constant
                         ? TDoubleKeyframe::Linear
                         : TDoubleKeyframe::Constant;
  auto setType     = [&](int col, int row, TDoubleKeyframe::Type type) {
    TDoubleParam *param = object(col)->getParam(TStageObject::T_X);
    TDoubleKeyframe k   = param->getKeyframeAt(row);
    k.m_type            = type;
    param->setKeyframe(k);
  };
  key(0, 0, 1);
  key(0, 1, 2);
  setType(0, 0, other);
  setType(0, 1, other);
  TKeyframeDataCore data;
  data.setKeyframes({{0, 0}, {1, 0}}, m_xsh);

  // before the others: from the last pasted one
  key(1, 8, 3);
  Positions positions = {{2, 1}};
  TKeyframeCmd::pasteKeyframes(data, positions, TKeyframeCmd::Rows(), m_ctx);
  EXPECT_EQ(keys(1), "2:1 3:2 8:3");
  EXPECT_EQ(type(1, 2), other);
  EXPECT_EQ(type(1, 3), preferred);

  // behind them: to the first one
  key(2, 0, 3);
  setType(2, 0, other);
  positions = {{4, 2}};
  TKeyframeCmd::pasteKeyframes(data, positions, TKeyframeCmd::Rows(), m_ctx);
  EXPECT_EQ(type(2, 0), preferred);
  EXPECT_EQ(type(2, 4), other);
}

// Whether the keys repeat was given to the column they were copied from,
// whichever one they were pasted in.
TEST_F(KeyframeCmds, RepeatedKeysArePastedInAnotherColumn) {
  key(0, 0, 1);
  key(0, 2, 2);
  object(0)->enableCycle(true);
  TKeyframeDataCore data;
  data.setKeyframes({{0, 0}, {2, 0}}, m_xsh);
  object(0)->enableCycle(false);

  Positions positions = {{0, 1}};
  TKeyframeCmd::pasteKeyframes(data, positions, TKeyframeCmd::Rows(), m_ctx);
  EXPECT_FALSE(object(0)->isCycleEnabled());
  EXPECT_TRUE(object(1)->isCycleEnabled());
  undo();
  EXPECT_FALSE(object(1)->isCycleEnabled());

  // a column that has its own animation goes on as it did
  key(2, 5, 1);
  positions = {{0, 2}};
  TKeyframeCmd::pasteKeyframes(data, positions, TKeyframeCmd::Rows(), m_ctx);
  EXPECT_FALSE(object(2)->isCycleEnabled());
}

TEST_F(KeyframeCmds, KeysAreDeletedWithTheirRows) {
  key(0, 0, 1);
  key(0, 2, 2);
  key(0, 6, 3);
  object(0)->enableCycle(true);
  EXPECT_TRUE(TKeyframeCmd::deleteKeyframes({{2, 0}}, {2, 3, 0, 0}, m_ctx));
  EXPECT_EQ(keys(0), "0:1 4:3");
  EXPECT_EQ(history(), "Delete Key Frames");
  undo();
  EXPECT_EQ(keys(0), "0:1 2:2 6:3");
  EXPECT_TRUE(object(0)->isCycleEnabled());

  EXPECT_FALSE(
      TKeyframeCmd::deleteKeyframes({{5, 0}}, TKeyframeCmd::Rows(), m_ctx));
}

// Undoing a deletion used to paste the keys again, and the interpolation of
// the ones around them changed.
TEST_F(KeyframeCmds, DeletedKeysComeBackWithTheirInterpolation) {
  key(0, 0, 0);
  key(0, 4, 10);
  key(0, 8, 0);
  ASSERT_TRUE(TKeyframeCmd::setInterpolation(
      TStageObjectId::ColumnId(0), 1, TDoubleKeyframe::Exponential, m_ctx));
  ASSERT_TRUE(TKeyframeCmd::setInterpolation(
      TStageObjectId::ColumnId(0), 5, TDoubleKeyframe::EaseInOut, m_ctx));
  TKeyframeCmd::deleteKeyframes({{4, 0}}, TKeyframeCmd::Rows(), m_ctx);
  undo();
  EXPECT_EQ(keys(0), "0:0 4:10 8:0");
  EXPECT_EQ(type(0, 0), TDoubleKeyframe::Exponential);
  EXPECT_EQ(type(0, 4), TDoubleKeyframe::EaseInOut);
}

//-----------------------------------------------------------------------------

TEST_F(KeyframeCmds, SelectedKeysMoveByOneRow) {
  key(0, 2, 1);
  key(0, 3, 2);
  key(0, 6, 3);
  Positions positions = {{2, 0}, {3, 0}};
  EXPECT_TRUE(TKeyframeCmd::shiftKeyframes(positions, 1, m_ctx));
  EXPECT_EQ(keys(0), "3:1 4:2 6:3");
  EXPECT_EQ(positions, (Positions{{3, 0}, {4, 0}}));
  EXPECT_EQ(history(), "Shift Key Frames Down");
  EXPECT_TRUE(TKeyframeCmd::shiftKeyframes(positions, 1, m_ctx));
  // there is one
  EXPECT_FALSE(TKeyframeCmd::shiftKeyframes(positions, 1, m_ctx));
  EXPECT_EQ(keys(0), "4:1 5:2 6:3");
  undo();
  undo();
  EXPECT_EQ(keys(0), "2:1 3:2 6:3");

  // not above the first row
  key(1, 0, 1);
  positions = {{0, 1}};
  EXPECT_FALSE(TKeyframeCmd::shiftKeyframes(positions, -1, m_ctx));
}

TEST_F(KeyframeCmds, AllTheKeysFromARowOnMove) {
  key(0, 1, 1);
  key(0, 3, 2);
  key(1, 5, 3);
  EXPECT_TRUE(TKeyframeCmd::shiftKeyframesFrom(2, 0, 1, 3, m_ctx));
  EXPECT_EQ(keys(0), "1:1 6:2");
  EXPECT_EQ(keys(1), "8:3");
  undo();
  EXPECT_EQ(keys(0), "1:1 3:2");
  EXPECT_EQ(keys(1), "5:3");
}

//-----------------------------------------------------------------------------

TEST_F(KeyframeCmds, TheInterpolationIsTheOneOfTheSpan) {
  const TStageObjectId id = TStageObjectId::ColumnId(0);
  TKeyframeCmd::toggleKeyframe(2, 0, m_ctx);
  TKeyframeCmd::toggleKeyframe(6, 0, m_ctx);
  EXPECT_TRUE(
      TKeyframeCmd::setInterpolation(id, 4, TDoubleKeyframe::Constant, m_ctx));
  EXPECT_EQ(type(0, 2), TDoubleKeyframe::Constant);
  undo();
  EXPECT_NE(type(0, 2), TDoubleKeyframe::Constant);

  // before the first key and after the last one there is no span
  EXPECT_FALSE(
      TKeyframeCmd::setInterpolation(id, 0, TDoubleKeyframe::Constant, m_ctx));
  EXPECT_FALSE(TKeyframeCmd::setAcceleration(id, 8, m_ctx));

  // only this type has eases
  TKeyframeCmd::setInterpolation(id, 4, TDoubleKeyframe::SpeedInOut, m_ctx);
  int r0, r1;
  double ease0, ease1;
  EXPECT_TRUE(TKeyframeCmd::setAcceleration(id, 4, m_ctx));
  ASSERT_TRUE(object(0)->getKeyframeSpan(4, r0, ease0, r1, ease1));
  EXPECT_DOUBLE_EQ(ease0, 4);
  EXPECT_DOUBLE_EQ(ease1, 0);
  EXPECT_TRUE(TKeyframeCmd::setDeceleration(id, 4, m_ctx));
  ASSERT_TRUE(object(0)->getKeyframeSpan(4, r0, ease0, r1, ease1));
  EXPECT_DOUBLE_EQ(ease0, 0);
  EXPECT_DOUBLE_EQ(ease1, 4);
  EXPECT_TRUE(TKeyframeCmd::setConstantSpeed(id, 4, m_ctx));
  ASSERT_TRUE(object(0)->getKeyframeSpan(4, r0, ease0, r1, ease1));
  EXPECT_DOUBLE_EQ(ease0, 0);
  EXPECT_DOUBLE_EQ(ease1, 0);
  undo();
  ASSERT_TRUE(object(0)->getKeyframeSpan(4, r0, ease0, r1, ease1));
  EXPECT_DOUBLE_EQ(ease1, 4);
}

//-----------------------------------------------------------------------------
// dragging

TEST_F(KeyframeCmds, DraggedKeysStopAtOthers) {
  key(0, 1, 1);
  key(0, 5, 2);
  TKeyframeCmd::Mover mover;
  mover.start({{1, 0}}, TKeyframeCmd::Mover::Move, false, m_ctx);
  EXPECT_TRUE(mover.moveTo(3));
  EXPECT_EQ(keys(0), "4:1 5:2");
  EXPECT_FALSE(mover.moveTo(4));
  EXPECT_EQ(keys(0), "4:1 5:2");
  EXPECT_TRUE(mover.moveTo(5));
  EXPECT_EQ(keys(0), "5:2 6:1");
  EXPECT_EQ(mover.getPositions(), (Positions{{6, 0}}));
  EXPECT_EQ(m_changes, 0);
  EXPECT_TRUE(mover.finish());
  undo();
  EXPECT_EQ(keys(0), "1:1 5:2");
  redo();
  EXPECT_EQ(keys(0), "5:2 6:1");
}

TEST_F(KeyframeCmds, DraggedKeysStopAtTheFirstRow) {
  key(0, 3, 1);
  key(0, 5, 2);
  TKeyframeCmd::Mover mover;
  mover.start({{3, 0}, {5, 0}}, TKeyframeCmd::Mover::Move, false, m_ctx);
  EXPECT_TRUE(mover.moveTo(-7));
  EXPECT_EQ(keys(0), "0:1 2:2");
  // where it began: not in the history
  EXPECT_TRUE(mover.moveTo(0));
  EXPECT_EQ(keys(0), "3:1 5:2");
  EXPECT_FALSE(mover.finish());
}

TEST_F(KeyframeCmds, DraggedKeysReplaceOthers) {
  key(0, 1, 1);
  key(0, 2, 2);
  key(0, 3, 3);
  TKeyframeCmd::Mover mover;
  mover.start({{1, 0}, {2, 0}}, TKeyframeCmd::Mover::Overwrite, false, m_ctx);
  EXPECT_TRUE(mover.moveTo(1));
  EXPECT_EQ(keys(0), "2:1 3:2");
  // the replaced one is there again
  EXPECT_TRUE(mover.moveTo(4));
  EXPECT_EQ(keys(0), "3:3 5:1 6:2");
  EXPECT_TRUE(mover.finish());
  undo();
  EXPECT_EQ(keys(0), "1:1 2:2 3:3");
}

TEST_F(KeyframeCmds, DraggedKeysMakeRoom) {
  key(0, 1, 1);
  key(0, 4, 2);
  TKeyframeCmd::Mover mover;
  mover.start({{1, 0}}, TKeyframeCmd::Mover::Insert, false, m_ctx);
  EXPECT_TRUE(mover.moveTo(3));
  EXPECT_EQ(keys(0), "4:1 5:2");
  EXPECT_TRUE(mover.moveTo(1));
  EXPECT_EQ(keys(0), "2:1 4:2");
}

TEST_F(KeyframeCmds, ACopyOfTheKeysIsDragged) {
  key(0, 1, 1);
  TKeyframeCmd::Mover mover;
  mover.start({{1, 0}}, TKeyframeCmd::Mover::Overwrite, true, m_ctx);
  EXPECT_TRUE(mover.moveTo(2));
  EXPECT_EQ(keys(0), "1:1 3:1");
  EXPECT_TRUE(mover.finish());
  undo();
  EXPECT_EQ(keys(0), "1:1");
}

TEST_F(KeyframeCmds, TheMovedKeysAreSelectedAgain) {
  std::vector<Positions> selected;
  m_ctx.moveKeyframeSelection = [&](const Positions &p) {
    selected.push_back(p);
  };
  key(0, 1, 1);
  TKeyframeCmd::Mover mover;
  mover.start({{1, 0}}, TKeyframeCmd::Mover::Move, false, m_ctx);
  mover.moveTo(3);
  mover.finish();
  undo();
  redo();
  EXPECT_EQ(selected, (std::vector<Positions>{{{1, 0}}, {{4, 0}}}));
}

// The ease is moved by the interface, which tells what there was.
TEST_F(KeyframeCmds, AnEaseThatWasDraggedComesBack) {
  const TStageObjectId id = TStageObjectId::ColumnId(0);
  key(0, 0, 0);
  key(0, 6, 10);
  TKeyframeCmd::ObjectKeyframes before;
  before.add(id, m_xsh);
  TStageObject::Keyframe k = object(0)->getKeyframe(0);
  k.m_easeOut              = 3;
  object(0)->setKeyframeWithoutUndo(0, k);
  TKeyframeCmd::addKeyframeHandleUndo(id, 0, before, m_ctx);
  int r0, r1;
  double ease0, ease1;
  undo();
  ASSERT_TRUE(object(0)->getKeyframeSpan(3, r0, ease0, r1, ease1));
  EXPECT_NE(ease0, 3);
  redo();
  ASSERT_TRUE(object(0)->getKeyframeSpan(3, r0, ease0, r1, ease1));
  EXPECT_DOUBLE_EQ(ease0, 3);
}

//-----------------------------------------------------------------------------

// The numbers of columns change under expressions, so in a file they may refer
// to themselves, or to each other: such a scene opened and the program ended,
// with no stack left (known issue 223)
TEST_F(KeyframeCmds, ExpressionsThatReferToThemselvesHaveAValue) {
  const auto y = [&](int col) {
    return object(col)->getParam(TStageObject::T_Y);
  };
  const auto express = [&](int col, const std::string &text) {
    TDoubleKeyframe k;
    k.m_frame          = 0;
    k.m_type           = TDoubleKeyframe::Expression;
    k.m_expressionText = text;
    y(col)->setKeyframe(k);
    k.m_frame = 9;
    k.m_type  = TDoubleKeyframe::Linear;
    k.m_value = 3;
    y(col)->setKeyframe(k);
  };
  for (int c = 0; c < 3; ++c) y(c);
  const double none = y(0)->getDefaultValue();

  express(0, "col1.y");
  EXPECT_EQ(none, y(0)->getValue(4));
  EXPECT_TRUE(dependsOn(y(0), y(0)));
  EXPECT_FALSE(dependsOn(y(0), y(2)));

  // one after the other, and one that asks for them from outside
  express(0, "col2.y");
  express(1, "col1.y");
  express(2, "col1.y");
  for (int c = 0; c < 3; ++c) EXPECT_EQ(none, y(c)->getValue(4)) << c;
  EXPECT_FALSE(dependsOn(y(0), y(2)));
  EXPECT_TRUE(dependsOn(y(2), y(1)));

  // who listens is told once, and that has an end too
  struct Listener final : public TParamObserver {
    int told = 0;
    void onChange(const TParamChange &) override { ++told; }
  } listener;
  y(2)->addObserver(&listener);
  TDoubleKeyframe k = y(1)->getKeyframe(1);
  k.m_value         = 5;
  y(1)->setKeyframe(k);
  EXPECT_GT(listener.told, 0);
  y(2)->removeObserver(&listener);

  // its own, but earlier: that has a value, and has it still
  express(0, "col1.y(frame - 1) + 2");
  const double first = y(0)->getValue(1),
               step  = y(0)->getValue(2) - first;  // 2, in inches
  EXPECT_GT(step, 0);
  for (int f = 3; f < 9; ++f)
    EXPECT_NEAR(first + step * (f - 1), y(0)->getValue(f), 1e-6) << f;

  // parameters that hold each other are never deleted
  for (int c = 0; c < 3; ++c) express(c, "0");
}
