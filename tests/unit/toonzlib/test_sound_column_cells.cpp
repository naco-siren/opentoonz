// The cells of a sound column (toonz/txshsoundcolumn.h) are not stored: the
// column keeps its levels with their start frames and makes a cell when one
// is asked for. getCell() returned a reference, so it made each cell with
// new and never freed it, releasing the level's reference at once to make
// up for it (known issue 136: one leak per call, every frame the xsheet or
// the scrubbing looked at; tests/lsan.supp let it through). Cells are
// returned by value now; under LeakSanitizer this test is the leak.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tnzsound.h"
#include "toonz/txshcell.h"
#include "toonz/txshsoundcolumn.h"
#include "toonz/txshsoundlevel.h"

#include <mutex>

TEST(SoundColumnCells, AreMadeAsAskedForAndHoldTheirLevel) {
  static std::once_flag soundIo;
  std::call_once(soundIo, initSoundIo);  // the wav reader
  TXshSoundLevelP level = new TXshSoundLevel(L"tone");
  level->setFrameRate(24);
  level->loadSoundTrack(nexttoonz_test::fixturePath("extras/tone_440hz.wav"));
  ASSERT_TRUE(level->getSoundTrack());
  {
    TXshSoundColumn column;
    for (int r = 0; r < 12; ++r)
      ASSERT_TRUE(column.setCell(r, TXshCell(level.getPointer(), TFrameId(r))));
    const int refs = level->getRefCount();
    for (int i = 0; i < 1000; ++i) {
      const TXshCell cell = column.getCell(5);
      ASSERT_EQ(cell.m_level.getPointer(), level.getPointer());
      ASSERT_EQ(cell.getFrameId(), TFrameId(5));
    }
    EXPECT_EQ(level->getRefCount(), refs);
    {
      // a cell kept holds its level, as any cell
      const TXshCell kept = column.getCell(3);
      EXPECT_EQ(level->getRefCount(), refs + 1);
    }
    EXPECT_EQ(level->getRefCount(), refs);
    // outside the column, empty cells
    EXPECT_TRUE(column.getCell(-1).isEmpty());
    EXPECT_TRUE(column.getCell(12).isEmpty());
    EXPECT_TRUE(column.getCell(1000).isEmpty());
  }
  EXPECT_EQ(level->getRefCount(), 1);
}
