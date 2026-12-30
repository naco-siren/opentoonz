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
#include "toonz/sceneproperties.h"
#include "toonz/toonzscene.h"
#include "toonz/tproject.h"
#include "toonz/txshcell.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txsheet.h"
#include "toutputproperties.h"
#include "toonz/txshsoundcolumn.h"
#include "toonz/txshsoundlevel.h"

#include <algorithm>
#include <mutex>
#include <string>
#include <vector>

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

// What another frame rate does to where the sound is (known issue 229). The
// tone is a second long.
namespace {

class SoundAndFrameRate : public ::testing::Test {
protected:
  ToonzScene scene;
  TXshSoundLevelP tone;

  void SetUp() override {
    static std::once_flag soundIo;
    std::call_once(soundIo, initSoundIo);
    TProjectManager::instance()->initializeScene(&scene);
    output().setFrameRate(24);
    tone = new TXshSoundLevel(L"tone");
    tone->setType(SND_XSHLEVEL);
    tone->setFrameRate(24);
    tone->loadSoundTrack(nexttoonz_test::fixturePath("extras/tone_440hz.wav"));
    ASSERT_TRUE(tone->getSoundTrack());
    ASSERT_EQ(tone->getFrameCount(), 24);
  }
  TOutputProperties &output() {
    return *scene.getProperties()->getOutputProperties();
  }
  // the sound's frames \p from to \p to, from this row on
  void put(int col, int row, int from, int to) {
    for (int f = from; f <= to; ++f)
      ASSERT_TRUE(scene.getXsheet()->setCell(
          row + f - from, col, TXshCell(tone.getPointer(), TFrameId(f))));
  }
  void setRate(double rate) {
    output().setFrameRate(rate);
    scene.updateSoundColumnFrameRate();
  }
  // "rows: the sound's frames", for each piece
  std::string pieces(int col) {
    std::string s;
    TXshColumn *column = scene.getXsheet()->getColumn(col);
    int first, last, r0, r1;
    column->getSoundColumn()->getRange(first, last);
    for (int r = first; r <= last; r = std::max(r, r1) + 1) {
      r1 = r;
      if (!column->getSoundColumn()->getLevelRange(r, r0, r1)) continue;
      const auto frame = [&](int row) {
        return std::to_string(
            scene.getXsheet()->getCell(row, col).getFrameId().getNumber());
      };
      if (!s.empty()) s += ", ";
      s += std::to_string(r0) + "-" + std::to_string(r1) + ": " + frame(r0) +
           "-" + frame(r1);
    }
    return s;
  }
};

TEST_F(SoundAndFrameRate, ItIsAtTheSameTime) {
  put(0, 48, 0, 23);
  ASSERT_EQ(pieces(0), "48-71: 0-23");
  setRate(12);
  EXPECT_EQ(pieces(0), "24-35: 0-11");
  setRate(24);
  EXPECT_EQ(pieces(0), "48-71: 0-23");
  setRate(30);
  EXPECT_EQ(pieces(0), "60-89: 0-29");
}

// Pieces that were made last did not know the rate they were made with.
TEST_F(SoundAndFrameRate, AlsoWhatWasCutInTwoOrPutBack) {
  put(0, 24, 0, 23);
  TXshSoundColumn *column = scene.getXsheet()->getColumn(0)->getSoundColumn();
  const TXshSoundColumnP before =
      static_cast<TXshSoundColumn *>(column->clone());
  column->insertEmptyCells(36, 12);
  ASSERT_EQ(pieces(0), "24-35: 0-11, 48-59: 12-23");
  setRate(12);
  EXPECT_EQ(pieces(0), "12-17: 0-5, 24-29: 6-11");
  setRate(24);
  column->assignLevels(before.getPointer());
  ASSERT_EQ(pieces(0), "24-47: 0-23");
  setRate(12);
  EXPECT_EQ(pieces(0), "12-23: 0-11");
}

TEST_F(SoundAndFrameRate, APieceShowsTheSamePartOfIt) {
  put(0, 24, 6, 17);
  setRate(48);
  EXPECT_EQ(pieces(0), "48-71: 12-35");
}

TEST_F(SoundAndFrameRate, TheSameSoundInSeveralPlaces) {
  put(0, 0, 0, 23);
  put(0, 24, 12, 23);
  put(1, 12, 0, 23);
  setRate(12);
  EXPECT_EQ(pieces(0), "0-11: 0-11, 12-17: 6-11");
  EXPECT_EQ(pieces(1), "6-17: 0-11");
}

TEST_F(SoundAndFrameRate, OnePieceIsNeverOnAnother) {
  // of one frame each, and more of them than there will be frames
  for (int i = 0; i < 12; ++i) put(0, 10 + i, 2 * i, 2 * i);
  put(0, 30, 0, 23);
  setRate(1);
  int last                = -1, r0, r1;
  TXshSoundColumn *column = scene.getXsheet()->getColumn(0)->getSoundColumn();
  std::vector<int> starts;
  for (int r = 0; r <= column->getMaxFrame(); ++r) {
    if (!column->getLevelRange(r, r0, r1)) continue;
    EXPECT_EQ(r0, r);
    EXPECT_EQ(r1, r);
    EXPECT_GT(r, last);
    last = r;
    starts.push_back(r);
  }
  EXPECT_EQ(starts.size(), 13u);
}

}  // namespace
