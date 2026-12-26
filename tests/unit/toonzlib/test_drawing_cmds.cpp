// The commands on drawings, the frames of a level and new levels, without Qt
// (step 21d of doc/nexttoonz_core_noqt.md): TDrawingCmd, and TLevelCmd's
// createLevel. What the application does with them is pinned in the running
// application (tools/appdrive).

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tconvert.h"
#include "tfx.h"
#include "tfxutil.h"
#include "timagecache.h"
#include "tpalette.h"
#include "trasterimage.h"
#include "tstroke.h"
#include "tsystem.h"
#include "ttoonzimage.h"
#include "tundo.h"
#include "tvectorimage.h"
#include "toonz/drawingdatacore.h"
#include "toonz/levelset.h"
#include "toonz/preferences.h"
#include "toonz/tcolumnhandlecore.h"
#include "toonz/tdrawingcmd.h"
#include "toonz/tframehandlecore.h"
#include "toonz/tfxhandlecore.h"
#include "toonz/tlevelcmd.h"
#include "toonz/tobjecthandlecore.h"
#include "toonz/tcolumnfx.h"
#include "toonz/toonzscene.h"
#include "toonz/tpalettehandlecore.h"
#include "toonz/tproject.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshcell.h"
#include "toonz/txshcolumn.h"
#include "toonz/txshlevelhandlecore.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshsimplelevel.h"
#include "toonz/txshzeraryfxcolumn.h"

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>

namespace {

const std::vector<int> AnyType = {PLI_XSHLEVEL, TZP_XSHLEVEL, OVL_XSHLEVEL};

class DrawingCmds : public ::testing::Test {
protected:
  void SetUp() override {
    TUndoManager::manager()->setUndoMemorySize(20);
    set(EnableAutocreation, true);
    set(EnableAutoStretch, true);
    set(EnableCreationInHoldCells, true);
    set(EnableAutoRenumber, true);
    set(syncLevelRenumberWithXsheet, true);
    m_defLevelType = Preferences::instance()->getDefLevelType();
    setDefLevelType(PLI_XSHLEVEL);

    ToonzScene *scene = new ToonzScene();
    TProjectManager::instance()->initializeScene(scene);
    m_sceneHandle.setScene(scene);
    m_xsh = scene->getXsheet();
    m_xsheetHandle.setXsheet(m_xsh);

    m_ctx.xsheet       = &m_xsheetHandle;
    m_ctx.scene        = &m_sceneHandle;
    m_ctx.object       = &m_objectHandle;
    m_ctx.fx           = &m_fxHandle;
    m_ctx.column       = &m_columnHandle;
    m_ctx.frame        = &m_frameHandle;
    m_ctx.level        = &m_levelHandle;
    m_ctx.levelPalette = &m_paletteHandle;
    m_frameHandle.setFrame(0);
    m_columnHandle.setColumnIndex(0);
  }

  void TearDown() override {
    // no image is to be taken for another (known issues 99, 157)
    EXPECT_EQ(join(TImageCache::instance()->misplacedAddresses()), "");
    TUndoManager::manager()->reset();
    m_levelHandle.setLevel(nullptr);
    m_xsheetHandle.setXsheet(nullptr);
    m_sceneHandle.setScene(nullptr);
    for (const auto &value : m_preferences)
      Preferences::instance()->setValue(value.first, value.second, false);
    setDefLevelType(m_defLevelType);
  }

  // for this test
  void set(PreferencesItemId id, bool value) {
    m_preferences.insert({id, Preferences::instance()->getBoolValue(id)});
    Preferences::instance()->setValue(id, value, false);
  }
  static void setDefLevelType(int type) {
    Preferences::instance()->setValue(DefLevelType, type, false);
  }

  ToonzScene *scene() const { return m_sceneHandle.getScene(); }

  static std::string join(const std::vector<std::string> &ids) {
    std::string s;
    for (const std::string &id : ids) s += (s.empty() ? "" : " ") + id;
    return s;
  }

  // a level "a" with these frames, each with as many strokes as its number
  TXshSimpleLevel *level(const std::vector<int> &frames) {
    TXshSimpleLevel *sl =
        scene()->createNewLevel(PLI_XSHLEVEL, L"a")->getSimpleLevel();
    for (int f : frames) {
      sl->setFrame(TFrameId(f), sl->createEmptyFrame());
      draw(sl, TFrameId(f), f);
    }
    return sl;
  }

  static void draw(TXshSimpleLevel *sl, const TFrameId &fid, int strokes) {
    TVectorImageP vi = sl->getFrame(fid, true);
    ASSERT_TRUE(vi);
    while (int(vi->getStrokeCount()) < strokes)
      vi->addStroke(new TStroke(std::vector<TPointD>{
          TPointD(0, vi->getStrokeCount() * 10), TPointD(5, 3),
          TPointD(90, vi->getStrokeCount() * 10)}));
  }

  // "1:1 2:2 2a:0": the level's frames, with the number of their strokes
  static std::string frames(TXshSimpleLevel *sl) {
    std::vector<TFrameId> fids;
    sl->getFids(fids);
    std::string s;
    for (const TFrameId &fid : fids) {
      TVectorImageP vi = sl->getFrame(fid, false);
      if (!s.empty()) s += ' ';
      s += std::to_string(fid.getNumber()) + ::to_string(fid.getLetterW()) +
           ":" + (vi ? std::to_string(vi->getStrokeCount()) : "?");
    }
    return s;
  }

  void put(int col, TXshSimpleLevel *sl, const std::vector<int> &fids) {
    for (int r = 0; r < int(fids.size()); ++r)
      if (fids[r]) m_xsh->setCell(r, col, TXshCell(sl, TFrameId(fids[r])));
  }

  std::string cells(int col) const {
    std::string s;
    int r0, r1;
    if (!m_xsh->getCellRange(col, r0, r1)) return s;
    for (int r = 0; r <= r1; ++r) {
      TXshCell c = m_xsh->getCell(r, col);
      if (r) s += ' ';
      s += c.isEmpty() ? std::string("-")
                       : std::to_string(c.m_frameId.getNumber()) +
                             ::to_string(c.m_frameId.getLetterW());
    }
    return s;
  }

  static std::string history() {
    TUndoManager *um = TUndoManager::manager();
    const int i      = um->getCurrentHistoryIndex();
    return i ? ::to_string(um->getUndoItem(i)->getHistoryString()) : "";
  }
  static void undo() { EXPECT_TRUE(TUndoManager::manager()->undo()); }
  static void redo() { EXPECT_TRUE(TUndoManager::manager()->redo()); }

  TImage *touch(int row, int col, TDrawingCreation &creation) {
    return TDrawingCmd::touchDrawing(
        row, col, TDrawingCmd::TouchOptions::fromPreferences(AnyType), creation,
        m_ctx);
  }

  TSceneHandleCore m_sceneHandle;
  TXsheetHandleCore m_xsheetHandle;
  TObjectHandleCore m_objectHandle;
  TFxHandleCore m_fxHandle;
  TColumnHandleCore m_columnHandle;
  TFrameHandleCore m_frameHandle;
  TXshLevelHandleCore m_levelHandle;
  TPaletteHandleCore m_paletteHandle;
  TXsheetCmdContext m_ctx;
  TXsheet *m_xsh = nullptr;
  std::map<PreferencesItemId, bool> m_preferences;
  int m_defLevelType = 0;
};

}  // namespace

//-----------------------------------------------------------------------------
// touchDrawing

TEST_F(DrawingCmds, TouchingAnEmptyColumnCreatesALevel) {
  TDrawingCreation creation;
  TVectorImageP vi = touch(2, 0, creation);
  ASSERT_TRUE(vi);
  EXPECT_EQ(cells(0), "- - 1");
  EXPECT_TRUE(creation.levelCreated);
  EXPECT_TRUE(creation.frameCreated);
  ASSERT_EQ(creation.cells.size(), 1u);
  TXshSimpleLevel *sl = m_xsh->getCell(2, 0).getSimpleLevel();
  EXPECT_EQ(sl->getType(), PLI_XSHLEVEL);
  EXPECT_EQ(sl->getFrame(TFrameId(1), false).getPointer(), vi.getPointer());

  // it is there now
  EXPECT_EQ(touch(2, 0, creation), vi.getPointer());
  EXPECT_FALSE(creation.frameCreated);

  // the preferred type, if it can be one
  setDefLevelType(TZP_XSHLEVEL);
  ASSERT_TRUE(touch(0, 1, creation));
  EXPECT_EQ(m_xsh->getCell(0, 1).getSimpleLevel()->getType(), TZP_XSHLEVEL);
  setDefLevelType(META_XSHLEVEL);
  ASSERT_TRUE(touch(0, 2, creation));
  EXPECT_EQ(m_xsh->getCell(0, 2).getSimpleLevel()->getType(), PLI_XSHLEVEL);

  set(EnableAutocreation, false);
  EXPECT_FALSE(touch(0, 3, creation));
  EXPECT_FALSE(creation.frameCreated);
  EXPECT_FALSE(touch(0, -1, creation));
}

TEST_F(DrawingCmds, TouchingAGapFillsItWithHolds) {
  TXshSimpleLevel *sl = level({1, 2});
  put(0, sl, {1, 0, 0, 0, 0, 2});
  TDrawingCreation creation;
  ASSERT_TRUE(touch(2, 0, creation));
  // the new frame is 2; what was 2 is 3
  EXPECT_EQ(cells(0), "1 1 2 2 2 3");
  EXPECT_EQ(frames(sl), "1:1 2:0 3:2");
  EXPECT_FALSE(creation.levelCreated);
  EXPECT_TRUE(creation.levelRenumbered);
  ASSERT_EQ(creation.cells.size(), 2u);
  EXPECT_EQ(creation.cells[0].type, TDrawingCreation::CellOps::BlankToExisting);
  EXPECT_EQ(creation.cells[1].type, TDrawingCreation::CellOps::BlankToNew);
}

//-----------------------------------------------------------------------------
// blank and duplicated drawings

TEST_F(DrawingCmds, BlankDrawingInAHoldIsUndone) {
  TXshSimpleLevel *sl = level({1, 2});
  put(0, sl, {1, 1, 1, 2});
  EXPECT_TRUE(TDrawingCmd::createBlankDrawing(1, 0, false, AnyType, m_ctx));
  EXPECT_EQ(cells(0), "1 2 2 3");
  EXPECT_EQ(frames(sl), "1:1 2:0 3:2");
  EXPECT_EQ(history(), "Create Blank Drawing");
  EXPECT_EQ(m_frameHandle.getFrame(), 1);
  undo();
  EXPECT_EQ(cells(0), "1 1 1 2");
  EXPECT_EQ(frames(sl), "1:1 2:2");
  redo();
  EXPECT_EQ(cells(0), "1 2 2 3");
  EXPECT_EQ(frames(sl), "1:1 2:0 3:2");

  // not a hold: there is a drawing
  TCmdResult result =
      TDrawingCmd::createBlankDrawing(3, 0, false, AnyType, m_ctx);
  EXPECT_FALSE(result);
  EXPECT_EQ(result.error,
            L"Unable to replace the current drawing with a blank drawing");
  // whatever the preferences say
  set(EnableAutocreation, false);
  set(EnableCreationInHoldCells, false);
  EXPECT_TRUE(TDrawingCmd::createBlankDrawing(2, 0, false, AnyType, m_ctx));
  EXPECT_EQ(cells(0), "1 2 3 4");
}

TEST_F(DrawingCmds, BlankDrawingInAnEmptyColumnIsUndone) {
  EXPECT_TRUE(TDrawingCmd::createBlankDrawing(0, 0, false, AnyType, m_ctx));
  TXshSimpleLevelP sl = m_xsh->getCell(0, 0).getSimpleLevel();
  ASSERT_TRUE(sl);
  EXPECT_EQ(scene()->getLevelSet()->getLevelCount(), 1);
  undo();
  EXPECT_EQ(cells(0), "");
  EXPECT_EQ(scene()->getLevelSet()->getLevelCount(), 0);
  redo();
  EXPECT_EQ(cells(0), "1");
  EXPECT_EQ(scene()->getLevelSet()->getLevelCount(), 1);

  m_xsh->getColumn(0)->lock(true);
  EXPECT_EQ(TDrawingCmd::createBlankDrawing(1, 0, false, AnyType, m_ctx).error,
            L"The current column is locked");
  EXPECT_EQ(TDrawingCmd::createBlankDrawing(1, -1, false, AnyType, m_ctx).error,
            L"Unable to create a blank drawing on the camera column");
}

// Known issue 133: the level is made before it turns out that the column does
// not take its drawings, and stays in the scene.
// Known issue 133: it left an empty level in the scene, that no undo took
// away.
TEST_F(DrawingCmds, AFailedBlankDrawingLeavesNoLevel) {
  TFxP card = TFxUtil::makeColorCard(TPixel32::Red);
  TXshZeraryFxColumn *column = new TXshZeraryFxColumn(8);
  column->getZeraryColumnFx()->setZeraryFx(card.getPointer());
  m_xsh->insertColumn(0, column);
  const int levels  = scene()->getLevelSet()->getLevelCount();
  const int history = TUndoManager::manager()->getHistoryCount();
  EXPECT_FALSE(
      TDrawingCmd::createBlankDrawing(8, 0, false, AnyType, m_ctx).error.empty());
  EXPECT_EQ(levels, scene()->getLevelSet()->getLevelCount());
  // within the fx's cells too
  EXPECT_FALSE(
      TDrawingCmd::createBlankDrawing(3, 0, false, AnyType, m_ctx).error.empty());
  EXPECT_FALSE(
      TDrawingCmd::insertBlankDrawing(3, 0, AnyType, m_ctx).error.empty());
  EXPECT_EQ(levels, scene()->getLevelSet()->getLevelCount());
  EXPECT_EQ(history, TUndoManager::manager()->getHistoryCount());
  // and an empty column still gets one
  EXPECT_TRUE(TDrawingCmd::createBlankDrawing(0, 1, false, AnyType, m_ctx));
  EXPECT_EQ(levels + 1, scene()->getLevelSet()->getLevelCount());
}

TEST_F(DrawingCmds, BlankDrawingIsInsertedAfterTheHold) {
  TXshSimpleLevel *sl = level({1, 2});
  put(0, sl, {1, 1, 2});
  EXPECT_TRUE(TDrawingCmd::insertBlankDrawing(0, 0, AnyType, m_ctx));
  EXPECT_EQ(cells(0), "1 1 2 3");
  EXPECT_EQ(frames(sl), "1:1 2:0 3:2");
  EXPECT_EQ(m_frameHandle.getFrame(), 2);
  undo();  // in one step
  EXPECT_EQ(cells(0), "1 1 2");
  EXPECT_EQ(frames(sl), "1:1 2:2");
  EXPECT_EQ(history(), "");
  redo();
  EXPECT_EQ(cells(0), "1 1 2 3");
}

TEST_F(DrawingCmds, DuplicateDrawingGoesInTheNextCell) {
  TXshSimpleLevel *sl = level({1, 2});
  put(0, sl, {1, 1, 2});
  std::string told;
  m_ctx.drawingChanged = [&](TXshSimpleLevel *, const TFrameId &fid) {
    told += std::to_string(fid.getNumber()) + " ";
  };
  EXPECT_TRUE(TDrawingCmd::duplicateDrawing(0, 0, AnyType, m_ctx));
  EXPECT_EQ(cells(0), "1 2 3");
  EXPECT_EQ(frames(sl), "1:1 2:1 3:2");
  EXPECT_EQ(history(), "Duplicate Drawing");
  EXPECT_EQ(told, "");
  undo();
  EXPECT_EQ(cells(0), "1 1 2");
  EXPECT_EQ(frames(sl), "1:1 2:2");
  redo();
  EXPECT_EQ(cells(0), "1 2 3");
  EXPECT_EQ(frames(sl), "1:1 2:1 3:2");
  EXPECT_EQ(told, "2 2 ");

  // the next cell has another drawing
  EXPECT_EQ(TDrawingCmd::duplicateDrawing(1, 0, AnyType, m_ctx).error,
            L"Unable to replace the current or next drawing with a duplicate "
            L"drawing");
  // nothing to copy, no message
  TCmdResult result = TDrawingCmd::duplicateDrawing(0, 1, AnyType, m_ctx);
  EXPECT_FALSE(result);
  EXPECT_EQ(result.error, L"");
}

//-----------------------------------------------------------------------------
// the frames of a level

TEST_F(DrawingCmds, FramesAreAddedAndDuplicated) {
  TXshSimpleLevel *sl = level({1, 2, 3});
  put(0, sl, {1, 2, 3});
  std::string icons;
  m_ctx.iconsChanged = [&](TXshSimpleLevel *, const std::set<TFrameId> &frames,
                           bool removed) {
    for (const TFrameId &fid : frames)
      icons += (removed ? "-" : "+") + std::to_string(fid.getNumber());
  };
  EXPECT_TRUE(TDrawingCmd::addFrames(sl, 2, 3, 1, m_ctx));
  EXPECT_EQ(frames(sl), "1:1 2:0 3:0 4:2 5:3");
  EXPECT_EQ(cells(0), "1 4 5");
  EXPECT_EQ(history(), "Add Frames  : Level a : Frame 2, 3");
  EXPECT_EQ(icons, "+2+3");
  undo();
  EXPECT_EQ(frames(sl), "1:1 2:2 3:3");
  EXPECT_EQ(cells(0), "1 2 3");
  EXPECT_EQ(icons, "+2+3-2-3");
  redo();
  EXPECT_EQ(frames(sl), "1:1 2:0 3:0 4:2 5:3");
  EXPECT_EQ(cells(0), "1 4 5");
  undo();

  EXPECT_TRUE(
      TDrawingCmd::duplicateFrames(sl, {TFrameId(1), TFrameId(2)}, m_ctx));
  EXPECT_EQ(frames(sl), "1:1 2:2 3:1 4:2 5:3");
  EXPECT_EQ(cells(0), "1 2 5");
  EXPECT_EQ(history(), "Duplicate  : Level a");
  undo();
  EXPECT_EQ(frames(sl), "1:1 2:2 3:3");
  EXPECT_EQ(cells(0), "1 2 3");
  redo();
  EXPECT_EQ(frames(sl), "1:1 2:2 3:1 4:2 5:3");

  EXPECT_FALSE(TDrawingCmd::addFrames(sl, 0, 3, 1, m_ctx));
  EXPECT_FALSE(TDrawingCmd::addFrames(sl, 1, 3, 0, m_ctx));
  EXPECT_FALSE(TDrawingCmd::duplicateFrames(sl, {}, m_ctx));
}

TEST_F(DrawingCmds, FramesAreRemovedAndCleared) {
  TXshSimpleLevel *sl = level({1, 2, 3});
  put(0, sl, {1, 2, 3});
  EXPECT_TRUE(TDrawingCmd::removeFrames(sl, {TFrameId(2)}, m_ctx));
  EXPECT_EQ(frames(sl), "1:1 3:3");
  EXPECT_EQ(cells(0), "1 2 3");
  EXPECT_EQ(history(), "Remove Frames  : Level a : Frame 2");
  undo();
  EXPECT_EQ(frames(sl), "1:1 2:2 3:3");
  redo();
  EXPECT_EQ(frames(sl), "1:1 3:3");
  undo();

  EXPECT_TRUE(
      TDrawingCmd::clearFrames(sl, {TFrameId(2), TFrameId(3)}, m_ctx));
  EXPECT_EQ(frames(sl), "1:1 2:0 3:0");
  EXPECT_EQ(history(), "Delete Frames  : Level a : Frame 2, 3");
  undo();
  EXPECT_EQ(frames(sl), "1:1 2:2 3:3");
  redo();
  EXPECT_EQ(frames(sl), "1:1 2:0 3:0");
}

// The history keeps the images of each command apart (known issue 124).
TEST_F(DrawingCmds, AFrameClearedTwiceComesBack) {
  TXshSimpleLevel *sl = level({1, 2});
  TDrawingCmd::clearFrames(sl, {TFrameId(2)}, m_ctx);
  EXPECT_EQ(frames(sl), "1:1 2:0");
  draw(sl, TFrameId(2), 5);
  TDrawingCmd::clearFrames(sl, {TFrameId(2)}, m_ctx);
  EXPECT_EQ(frames(sl), "1:1 2:0");
  undo();
  EXPECT_EQ(frames(sl), "1:1 2:5");
  undo();
  EXPECT_EQ(frames(sl), "1:1 2:2");
  redo();
  redo();
  EXPECT_EQ(frames(sl), "1:1 2:0");
  undo();
  undo();
  EXPECT_EQ(frames(sl), "1:1 2:2");
}

TEST_F(DrawingCmds, AFrameRemovedTwiceComesBack) {
  TXshSimpleLevel *sl = level({1, 2});
  TDrawingCmd::removeFrames(sl, {TFrameId(2)}, m_ctx);
  EXPECT_EQ(frames(sl), "1:1");
  sl->setFrame(TFrameId(2), sl->createEmptyFrame());
  draw(sl, TFrameId(2), 5);
  TDrawingCmd::removeFrames(sl, {TFrameId(2)}, m_ctx);
  undo();
  EXPECT_EQ(frames(sl), "1:1 2:5");
  // the first one again, over the frame made in between
  undo();
  EXPECT_EQ(frames(sl), "1:1 2:2");
}

// The frames may be the selection's own set, which the listeners empty.
TEST_F(DrawingCmds, FramesAreCut) {
  TXshSimpleLevel *sl = level({1, 2, 3});
  std::set<TFrameId> selected = {TFrameId(2)};
  m_ctx.iconsChanged = [&](TXshSimpleLevel *, const std::set<TFrameId> &,
                           bool) { selected.clear(); };
  std::unique_ptr<DrawingDataCore> data =
      TDrawingCmd::cutFrames(sl, selected, m_ctx);
  ASSERT_TRUE(data);
  EXPECT_EQ(frames(sl), "1:1 3:3");
  EXPECT_EQ(history(), "Cut Frames  : Level a : Frame 2");
  undo();
  EXPECT_EQ(frames(sl), "1:1 2:2 3:3");
  redo();
  EXPECT_EQ(frames(sl), "1:1 3:3");

  selected = {TFrameId(1)};
  TDrawingCmd::removeFrames(sl, selected, m_ctx);
  undo();
  EXPECT_EQ(frames(sl), "1:1 3:3");
}

// Its undo left the numbers of the frames behind as they were.
TEST_F(DrawingCmds, FramesSwing) {
  TXshSimpleLevel *sl = level({1, 2, 3, 4});
  put(0, sl, {1, 2, 3, 4});
  EXPECT_TRUE(TDrawingCmd::swingFrames(
      sl, {TFrameId(1), TFrameId(2), TFrameId(3)}, m_ctx));
  EXPECT_EQ(frames(sl), "1:1 2:2 3:3 4:3 5:2 6:4");
  EXPECT_EQ(cells(0), "1 2 3 6");
  EXPECT_EQ(history(), "Swing  : Level a");
  undo();
  EXPECT_EQ(frames(sl), "1:1 2:2 3:3 4:4");
  EXPECT_EQ(cells(0), "1 2 3 4");
  redo();
  EXPECT_EQ(frames(sl), "1:1 2:2 3:3 4:3 5:2 6:4");
}

TEST_F(DrawingCmds, FramesThatDifferByTheirLetterAreKeptApart) {
  TXshSimpleLevel *sl = level({1});
  const TFrameId a(2, 'a'), b(2, 'b');
  for (const TFrameId &fid : {a, b})
    sl->setFrame(fid, sl->createEmptyFrame());
  draw(sl, a, 3);
  draw(sl, b, 4);
  const std::string before = frames(sl);
  EXPECT_EQ(before, "1:1 2a:3 2b:4");
  TDrawingCmd::clearFrames(sl, {a, b}, m_ctx);
  EXPECT_EQ(frames(sl), "1:1 2a:0 2b:0");
  undo();
  EXPECT_EQ(frames(sl), before);
  redo();
  EXPECT_EQ(frames(sl), "1:1 2a:0 2b:0");
  // two frames, not the same one twice
  draw(sl, a, 1);
  EXPECT_EQ(frames(sl), "1:1 2a:1 2b:0");
  undo();
  TDrawingCmd::removeFrames(sl, {a, b}, m_ctx);
  undo();
  EXPECT_EQ(frames(sl), before);
}

// Known issue 130: the images of a copy went in the image cache by the frame's
// number, under the address of the data.
TEST_F(DrawingCmds, FramesThatDifferByTheirLetterAreCopied) {
  TXshSimpleLevel *sl = level({1});
  const TFrameId a(2, 'a'), b(2, 'b');
  for (const TFrameId &fid : {a, b})
    sl->setFrame(fid, sl->createEmptyFrame());
  draw(sl, a, 3);
  draw(sl, b, 4);
  TDrawingCmd::duplicateFrames(sl, {a, b}, m_ctx);
  EXPECT_EQ(frames(sl), "1:1 2a:3 2b:4 3b:3 4b:4");
  undo();
  EXPECT_EQ(frames(sl), "1:1 2a:3 2b:4");
  redo();
  EXPECT_EQ(frames(sl), "1:1 2a:3 2b:4 3b:3 4b:4");

  std::set<TFrameId> copied = {a, b}, pasted = {TFrameId(8), TFrameId(9)};
  DrawingDataCore data;
  data.setLevelFrames(sl, copied);
  data.getLevelFrames(sl, pasted, DrawingDataCore::OVER_SELECTION, true, true,
                      m_xsh);
  EXPECT_EQ(frames(sl), "1:1 2a:3 2b:4 3b:3 4b:4 8:3 9:4");
}

TEST_F(DrawingCmds, ACopyKeepsItsImagesForAsLongAsItIsThere) {
  TXshSimpleLevel *sl     = level({1, 2});
  std::set<TFrameId> two  = {TFrameId(2)};
  std::set<TFrameId> nine = {TFrameId(9)};
  // the second data is where the first one was
  std::optional<DrawingDataCore> clipboard(std::in_place);
  clipboard->setLevelFrames(sl, two);
  std::unique_ptr<DrawingDataCore> history(new DrawingDataCore(&*clipboard));
  const std::string id = history->m_imageSet.begin()->second;
  clipboard.reset();
  draw(sl, TFrameId(2), 5);
  clipboard.emplace();
  clipboard->setLevelFrames(sl, two);
  history->getLevelFrames(sl, nine, DrawingDataCore::OVER_SELECTION, true,
                          true, m_xsh);
  EXPECT_EQ(frames(sl), "1:1 2:5 9:2");
  clipboard->getLevelFrames(sl, nine, DrawingDataCore::OVER_SELECTION, true,
                            true, m_xsh);
  EXPECT_EQ(frames(sl), "1:1 2:5 9:5");
  EXPECT_TRUE(TImageCache::instance()->isCached(id));
  history.reset();
  EXPECT_FALSE(TImageCache::instance()->isCached(id));
}

//-----------------------------------------------------------------------------
// new levels

TEST_F(DrawingCmds, NewLevelGoesInTheColumnOrInANewOne) {
  const TFilePath folder =
      nexttoonz_test::makeScratchDir("new_level") + "drawings";
  TLevelCmd::TNewLevel params;
  params.type       = TZP_XSHLEVEL;
  params.name       = L"b";
  params.from       = 1;
  params.to         = 5;
  params.inc        = 2;
  params.step       = 2;
  params.folder     = folder;
  params.resolution = TDimension(40, 30);
  params.dpi        = 72;
  EXPECT_TRUE(TLevelCmd::createLevel(params, m_ctx));
  EXPECT_EQ(cells(0), "1 1 3 3 5 5");
  EXPECT_EQ(history(), "Create Level b at Column 1");
  EXPECT_TRUE(TSystem::doesExistFileOrLevel(folder + "b.tlv"));
  TXshSimpleLevelP sl = m_xsh->getCell(0, 0).getSimpleLevel();
  TToonzImageP ti     = sl->getFrame(TFrameId(3), false);
  ASSERT_TRUE(ti);
  EXPECT_EQ(ti->getSize(), TDimension(40, 30));
  undo();
  EXPECT_EQ(cells(0), "");
  EXPECT_EQ(scene()->getLevelSet()->getLevelCount(), 0);
  redo();
  EXPECT_EQ(cells(0), "1 1 3 3 5 5");

  // the name is taken
  bool nameTaken;
  TCmdResult result = TLevelCmd::checkNewLevel(params, m_ctx, nameTaken);
  EXPECT_FALSE(result);
  EXPECT_TRUE(nameTaken);
  EXPECT_EQ(result.error,
            L"The level name specified is already used: please choose a "
            L"different level name");

  // the cells are taken: in a new column
  params.name = L"c";
  params.type = PLI_XSHLEVEL;
  params.to   = 1;
  EXPECT_TRUE(TLevelCmd::createLevel(params, m_ctx));
  EXPECT_EQ(cells(1), "1 1");
  EXPECT_EQ(m_columnHandle.getColumnIndex(), 1);
  EXPECT_FALSE(TSystem::doesExistFileOrLevel(folder + "c.pli"));
  undo();
  EXPECT_EQ(m_xsh->getColumnCount(), 1);

  params.name = L"";
  EXPECT_EQ(TLevelCmd::createLevel(params, m_ctx).error,
            L"No level name specified: please choose a valid level name");
  params.name = L"d";
  params.from = 3;
  EXPECT_EQ(TLevelCmd::createLevel(params, m_ctx).error,
            L"Invalid frame range");
  params.to  = 3;
  params.inc = 0;
  EXPECT_EQ(TLevelCmd::createLevel(params, m_ctx).error,
            L"Invalid increment value");
  EXPECT_EQ(m_xsh->getColumnCount(), 1);
}

//-----------------------------------------------------------------------------
// the image cache under renumbering

// The level strip's icon of a frame is in the image cache under the frame's
// icon id. Renumbering moved the icon of frame 3 onto that of a frame 2 that
// still had one, and the cache kept the old icon's raster address with that
// id (known issue 157): a raster made later at the address, here the old one
// itself, was taken for frame 2's icon. In the application that was at random
// the copy of a frame being duplicated, which then got an icon for picture.
TEST_F(DrawingCmds, AnIconRenumberedOverAnotherOneIsForgotten) {
  TXshSimpleLevel *sl = level({1, 3});
  TImageCache *cache  = TImageCache::instance();
  TRaster32P ras(8, 6);
  ras->fill(TPixel32::Red);
  TRasterImageP oldIcon(ras);
  cache->add(sl->getIconId(TFrameId(2)), oldIcon);

  sl->renumber({TFrameId(1), TFrameId(2)});
  EXPECT_EQ(frames(sl), "1:1 2:3");
  EXPECT_EQ(join(cache->misplacedAddresses()), "");

  cache->add("nt157_probe", oldIcon);
  TRasterImageP got = cache->get("nt157_probe", false);
  ASSERT_TRUE(got);
  EXPECT_EQ(TRaster32P(got->getRaster())->pixels(0)[0], TPixel32::Red);
  got = TRasterImageP();
  cache->remove("nt157_probe");
  EXPECT_EQ(frames(sl), "1:1 2:3");
}
