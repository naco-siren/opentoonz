// What the editing commands copy, keep for their undo and put back, without
// Qt (step 21a of doc/nexttoonz_core_noqt.md): cells (TCellDataCore), columns
// with their stage objects and fxs (StageObjectsDataCore), frames of a level
// (DrawingDataCore). The commands that use them are pinned in the running
// application (tools/appdrive).

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tfxutil.h"
#include "timagecache.h"
#include "tpalette.h"
#include "tstroke.h"
#include "tvectorimage.h"
#include "toonz/celldatacore.h"
#include "toonz/drawingdatacore.h"
#include "toonz/fxdag.h"
#include "toonz/stageobjectsdatacore.h"
#include "toonz/tcolumnfxset.h"
#include "toonz/tcolumnfx.h"
#include "toonz/toonzscene.h"
#include "toonz/tproject.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txsheet.h"
#include "toonz/txshcell.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txshcolumn.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshsimplelevel.h"
#include "toonz/txshzeraryfxcolumn.h"
#include "toonz/txshzeraryfxlevel.h"

#include <memory>
#include <string>

namespace {

class XsheetData : public ::testing::Test {
protected:
  void SetUp() override {
    m_scene.reset(new ToonzScene());
    TProjectManager::instance()->initializeScene(m_scene.get());
    m_xsh = m_scene->getXsheet();
    m_a   = level(L"xsh_data_a");
    m_b   = level(L"xsh_data_b");
  }

  TXshSimpleLevel *level(const std::wstring &name) {
    return m_scene->createNewLevel(PLI_XSHLEVEL, name)->getSimpleLevel();
  }

  static TXshCell cell(TXshSimpleLevel *sl, int frame) {
    return TXshCell(sl, TFrameId(frame));
  }

  void fill(int col, TXshSimpleLevel *sl, int count) {
    for (int r = 0; r < count; ++r) m_xsh->setCell(r, col, cell(sl, r + 1));
  }

  // "a1 a2 - b1": the column's cells from row 0
  std::string cells(int col) const { return cells(m_xsh, col); }
  std::string cells(TXsheet *xsh, int col) const {
    std::string s;
    int r0, r1;
    if (!xsh->getCellRange(col, r0, r1)) return s;
    for (int r = 0; r <= r1; ++r) {
      TXshCell c = xsh->getCell(r, col);
      if (r) s += ' ';
      if (c.isEmpty())
        s += '-';
      else
        s += (c.getSimpleLevel() == m_a ? "a" : "b") +
             std::to_string(c.m_frameId.getNumber());
    }
    return s;
  }

  // Frames 1..count, frame i with i strokes.
  static void draw(TXshSimpleLevel *sl, int count) {
    for (int i = 1; i <= count; ++i) {
      TVectorImageP vi = new TVectorImage();
      vi->setPalette(sl->getPalette());
      for (int s = 0; s < i; ++s)
        vi->addStroke(new TStroke(std::vector<TThickPoint>{
            TThickPoint(0, 10 * s, 1), TThickPoint(5, 10 * s, 1),
            TThickPoint(10, 10 * s, 1)}));
      sl->setFrame(TFrameId(i), vi.getPointer());
    }
  }

  // "1:1 2:2": frame number and how many strokes it has
  static std::string frames(TXshSimpleLevel *sl) {
    std::string s;
    std::vector<TFrameId> fids;
    sl->getFids(fids);
    for (const TFrameId &fid : fids) {
      TVectorImageP vi = sl->getFrame(fid, false);
      if (!s.empty()) s += ' ';
      s += std::to_string(fid.getNumber()) + ":" +
           (vi ? std::to_string(vi->getStrokeCount()) : "none");
    }
    return s;
  }

  std::unique_ptr<ToonzScene> m_scene;
  TXsheet *m_xsh       = nullptr;
  TXshSimpleLevel *m_a = nullptr;
  TXshSimpleLevel *m_b = nullptr;
};

}  // namespace

//-----------------------------------------------------------------------------
// cells

TEST_F(XsheetData, CellsAreInsertedOrReplaceTheOldOnes) {
  fill(0, m_a, 4);
  fill(1, m_b, 3);

  TCellDataCore data;
  data.setCells(m_xsh, 1, 0, 2, 1);
  EXPECT_EQ(data.getRowCount(), 2);
  EXPECT_EQ(data.getColCount(), 2);
  EXPECT_EQ(data.getCell(1, 0), cell(m_a, 3));
  EXPECT_EQ(data.getCell(0, 1), cell(m_b, 2));

  int r1, c1;
  EXPECT_TRUE(data.getCells(m_xsh, 0, 0, r1, c1));
  EXPECT_EQ(r1, 1);
  EXPECT_EQ(c1, 1);
  EXPECT_EQ(cells(0), "a2 a3 a1 a2 a3 a4");
  EXPECT_EQ(cells(1), "b2 b3 b1 b2 b3");

  EXPECT_TRUE(data.getCells(m_xsh, 2, 0, r1, c1, false));
  EXPECT_EQ(cells(0), "a2 a3 a2 a3 a3 a4");
  EXPECT_EQ(cells(1), "b2 b3 b2 b3 b3");
}

// A zerary fx column and its level held a reference on each other, so
// neither was ever freed (known issue 22); the level points back at its
// column without one now. Copied cells keep the column they come from, for
// pasting takes the fx from there, also into another scene once the first
// one is gone.
TEST_F(XsheetData, ZeraryColumnsAreFreedAndCopiedCellsKeepTheirFx) {
  {
    TXshColumnP column = new TXshZeraryFxColumn(3);
    EXPECT_EQ(column->getRefCount(), 1);  // was 2: its level held it
  }

  TFxP card = TFxUtil::makeColorCard(TPixel32(30, 50, 110, 255));
  auto source = std::make_unique<ToonzScene>();
  TProjectManager::instance()->initializeScene(source.get());
  auto *column = new TXshZeraryFxColumn(3);
  column->getZeraryColumnFx()->setZeraryFx(card.getPointer());
  source->getXsheet()->insertColumn(0, column);

  auto data = std::make_unique<TCellDataCore>();
  data->setCells(source->getXsheet(), 0, 0, 2, 0);
  TXshLevelP level = data->getCell(0, 0).m_level;
  ASSERT_TRUE(level->getZeraryFxLevel());
  EXPECT_EQ(level->getZeraryFxLevel()->getColumn(), column);
  source.reset();  // the column lives on in the copied cells only
  EXPECT_EQ(level->getZeraryFxLevel()->getColumn(), column);

  ToonzScene target;
  TProjectManager::instance()->initializeScene(&target);
  int r1, c1;
  EXPECT_TRUE(data->getCells(target.getXsheet(), 0, 0, r1, c1));
  TXshColumn *pasted = target.getXsheet()->getColumn(0);
  ASSERT_TRUE(pasted && pasted->getZeraryFxColumn());
  TFx *fx = pasted->getZeraryFxColumn()->getZeraryColumnFx()->getZeraryFx();
  ASSERT_TRUE(fx);
  EXPECT_NE(fx, card.getPointer());  // a clone
  EXPECT_EQ(fx->getFxType(), card->getFxType());
  EXPECT_EQ(pasted->getMaxFrame(), 2);

  data.reset();  // and now it is freed: its level no longer points at it
  EXPECT_EQ(level->getZeraryFxLevel()->getColumn(), nullptr);
}

TEST_F(XsheetData, CellsStayOutOfALockedColumn) {
  fill(0, m_a, 2);
  fill(1, m_b, 2);
  TCellDataCore data;
  data.setCells(m_xsh, 0, 0, 0, 1);
  m_xsh->getColumn(0)->lock(true);

  EXPECT_FALSE(data.canChange(m_xsh, 0));
  EXPECT_TRUE(data.canChange(m_xsh, 1));
  int r1, c1;
  data.getCells(m_xsh, 0, 0, r1, c1);
  EXPECT_EQ(cells(0), "a1 a2");
  EXPECT_EQ(cells(1), "b1 b1 b2");
}

TEST_F(XsheetData, NumbersKeepTheLevelOfTheColumn) {
  fill(0, m_a, 3);
  fill(1, m_b, 3);
  fill(2, m_b, 3);
  TCellDataCore data;
  data.setCells(m_xsh, 1, 0, 2, 0);

  // one column of numbers goes to every column asked for
  int r1 = 0, c1 = 2;
  EXPECT_TRUE(data.getNumbers(m_xsh, m_scene.get(), 0, 1, r1, c1));
  EXPECT_EQ(r1, 1);
  EXPECT_EQ(c1, 2);
  EXPECT_EQ(cells(1), "b2 b3 b3");
  EXPECT_EQ(cells(2), "b2 b3 b3");
}

//-----------------------------------------------------------------------------
// columns

TEST_F(XsheetData, ColumnsComeBackWithTheirParents) {
  fill(0, m_a, 3);
  fill(1, m_b, 2);
  const TStageObjectId peg = TStageObjectId::PegbarId(0);
  m_xsh->getStageObject(peg);
  m_xsh->setStageObjectParent(TStageObjectId::ColumnId(1), peg);
  m_xsh->getStageObject(TStageObjectId::ColumnId(1))->setName("second");

  StageObjectsDataCore data;
  EXPECT_TRUE(data.isEmpty());
  data.storeObjects({TStageObjectId::ColumnId(1), peg}, m_xsh,
                    StageObjectsDataCore::eDoClone);
  EXPECT_FALSE(data.isEmpty());

  std::set<int> indices{0};
  std::list<int> splines;
  std::map<TStageObjectId, TStageObjectId> ids;
  std::map<TFx *, TFx *> fxs;
  const std::vector<TStageObjectId> restored =
      data.restoreObjects(indices, splines, m_xsh,
                          StageObjectsDataCore::eDoClone, ids, fxs);

  // the pegbar's id is taken: the new one has the next
  EXPECT_EQ(restored, (std::vector<TStageObjectId>{TStageObjectId::PegbarId(1),
                                                   TStageObjectId::ColumnId(0)}));
  EXPECT_EQ(ids.at(peg), TStageObjectId::PegbarId(1));
  EXPECT_EQ(ids.at(TStageObjectId::ColumnId(1)), TStageObjectId::ColumnId(0));
  EXPECT_EQ(fxs.size(), 1u);
  EXPECT_EQ(m_xsh->getColumnCount(), 3);
  EXPECT_EQ(cells(0), "b1 b2");
  EXPECT_EQ(cells(1), "a1 a2 a3");
  EXPECT_EQ(cells(2), "b1 b2");
  TStageObject *obj = m_xsh->getStageObject(TStageObjectId::ColumnId(0));
  EXPECT_EQ(obj->getName(), "second");
  EXPECT_EQ(obj->getParent(), TStageObjectId::PegbarId(1));
}

TEST_F(XsheetData, AColumnTakenOutIsTheSameColumnWhenPutBack) {
  fill(0, m_a, 3);
  TXshColumn *column = m_xsh->getColumn(0);
  StageObjectsDataCore data;
  data.storeColumns({0}, m_xsh, 0);
  data.storeColumnFxs({0}, m_xsh, 0);
  m_xsh->removeColumn(0);
  EXPECT_EQ(m_xsh->getColumnCount(), 0);

  std::set<int> indices{0};
  std::list<int> splines;
  data.restoreObjects(indices, splines, m_xsh, 0);
  EXPECT_EQ(m_xsh->getColumn(0), column);
  EXPECT_EQ(cells(0), "a1 a2 a3");
}

TEST_F(XsheetData, ASheetIsNotPutInItself) {
  TXshChildLevel *child =
      m_scene->createNewLevel(CHILD_XSHLEVEL)->getChildLevel();
  m_xsh->setCell(0, 0, TXshCell(child, TFrameId(1)));
  StageObjectsDataCore data;
  data.storeColumns({0}, m_xsh, StageObjectsDataCore::eDoClone);
  EXPECT_FALSE(data.checkCircularReferences(m_xsh));
  EXPECT_TRUE(data.checkCircularReferences(child->getXsheet()));
}

//-----------------------------------------------------------------------------
// frames of a level

TEST_F(XsheetData, FramesOfALevelArePutInThreeWays) {
  const std::set<TFrameId> source{TFrameId(1), TFrameId(2)};
  const struct {
    DrawingDataCore::ImageSetType m_type;
    const char *m_frames, *m_cells;
  } cases[] = {
      // before the selected one, the rest moves; the cells follow
      {DrawingDataCore::INSERT, "1:1 2:1 3:2 4:2 5:3", "a1 a4 a5"},
      // where the copied ones were
      {DrawingDataCore::OVER_FRAMEID, "1:1 2:2 3:3", "a1 a2 a3"},
      // on the selected ones
      {DrawingDataCore::OVER_SELECTION, "1:1 2:1 3:3", "a1 a2 a3"}};
  for (const auto &c : cases) {
    SCOPED_TRACE(int(c.m_type));
    TXshSimpleLevel *sl = m_a = level(L"xsh_data_frames");
    draw(sl, 3);
    fill(0, sl, 3);
    DrawingDataCore data;
    std::set<TFrameId> copied = source;
    data.setLevelFrames(sl, copied);

    std::set<TFrameId> frames{TFrameId(2)};
    ASSERT_TRUE(data.canGetLevelFrames(sl, frames, c.m_type));
    const DrawingDataCore::Changes changes =
        data.getLevelFrames(sl, frames, c.m_type, true, true, m_xsh);
    EXPECT_EQ(XsheetData::frames(sl), c.m_frames);
    EXPECT_EQ(cells(0), c.m_cells);
    EXPECT_EQ(changes.m_xsheet, c.m_type == DrawingDataCore::INSERT);
    EXPECT_FALSE(changes.m_styleAdded);
  }
}

TEST_F(XsheetData, FramesGoOnlyToALevelThatCanHaveThem) {
  draw(m_a, 1);
  std::set<TFrameId> frames{TFrameId(1)};
  DrawingDataCore data;
  data.setLevelFrames(m_a, frames);
  TXshSimpleLevel *raster =
      m_scene->createNewLevel(OVL_XSHLEVEL, L"xsh_data_r")->getSimpleLevel();
  TXshSimpleLevel *toonz =
      m_scene->createNewLevel(TZP_XSHLEVEL, L"xsh_data_t")->getSimpleLevel();
  EXPECT_FALSE(
      data.canGetLevelFrames(raster, frames, DrawingDataCore::INSERT));
  EXPECT_TRUE(data.canGetLevelFrames(toonz, frames, DrawingDataCore::INSERT));
  EXPECT_FALSE(data.canGetLevelFrames(nullptr, frames, DrawingDataCore::INSERT));
  // no frame is selected: only the copied ones' own places
  EXPECT_FALSE(data.canGetLevelFrames(m_b, {}, DrawingDataCore::INSERT));
  EXPECT_TRUE(data.canGetLevelFrames(m_b, {}, DrawingDataCore::OVER_FRAMEID));
}

TEST_F(XsheetData, RoomIsMadeInSubXsheetsToo) {
  draw(m_a, 3);
  TXshChildLevel *child =
      m_scene->createNewLevel(CHILD_XSHLEVEL)->getChildLevel();
  m_xsh->setCell(0, 0, TXshCell(child, TFrameId(1)));
  child->getXsheet()->setCell(0, 0, cell(m_a, 2));
  child->getXsheet()->setCell(1, 0, cell(m_a, 1));

  EXPECT_FALSE(makeSpaceForFrames(m_a, {TFrameId(7)}, m_xsh));
  EXPECT_EQ(frames(m_a), "1:1 2:2 3:3");
  EXPECT_TRUE(makeSpaceForFrames(m_a, {TFrameId(2), TFrameId(3)}, m_xsh));
  EXPECT_EQ(frames(m_a), "1:1 4:2 5:3");
  EXPECT_EQ(cells(child->getXsheet(), 0), "a4 a1");
}

TEST_F(XsheetData, AFrameNumberGrowsWithItsLetterKept) {
  const TFrameId fid = TFrameId(3, 'b', 3, '_') + 2;
  EXPECT_EQ(fid, TFrameId(5, 'b'));
  EXPECT_EQ(fid.getZeroPadding(), 3);
  EXPECT_EQ(fid.getStartSeqInd(), '_');
}
