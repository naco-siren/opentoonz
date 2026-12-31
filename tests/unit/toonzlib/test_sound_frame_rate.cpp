// Where a sound is in the sheet's mixed sound (TXsheet::makeSound), which is
// what a movie gets: at the time its frame has on screen, also when the scene
// does not have a whole number of frames in a second.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tnzsound.h"
#include "tsound_io.h"
#include "tsystem.h"
#include "toonz/txshcell.h"
#include "toonz/txsheet.h"
#include "toonz/txshsoundcolumn.h"
#include "toonz/txshsoundlevel.h"

#include <filesystem>
#include <mutex>
#include <string>

namespace {

const int sampleRate = 44100;

// Half a second that begins with a click, from a file: only that says how long
// a sound is
TXshSoundLevelP click(double fps) {
  static std::once_flag soundIo;
  std::call_once(soundIo, initSoundIo);
  const std::filesystem::path path =
      std::filesystem::temp_directory_path() /
      ("nexttoonz_click_" + std::to_string(TSystem::getProcessId()) + ".wav");
  const TINT32 count = sampleRate / 2;
  TSoundTrackP track =
      TSoundTrack::create(sampleRate, 16, 1, count, TSound::INT);
  track->blank(0, count - 1);
  short *samples = (short *)track->getRawData();
  samples[0]     = 20000;
  TSoundTrackWriter::save(TFilePath(path.string()), track);
  TXshSoundLevelP level = new TXshSoundLevel(L"click");
  level->setFrameRate(fps);
  level->loadSoundTrack(TFilePath(path.string()));
  std::filesystem::remove(path);
  return level;
}

// Which sample of the mixed sound it is, the sound being at that row
int clickAt(int row, double fps) {
  TXshSoundLevelP level   = click(fps);
  TXshSoundColumn *column = new TXshSoundColumn;
  TXsheetP sheet          = new TXsheet;
  sheet->insertColumn(0, column);
  for (int r = 0; r < level->getFrameCount(); ++r)
    if (!column->setCell(row + r, TXshCell(level.getPointer(), TFrameId(r))))
      return -1;
  sheet->updateFrameCount();
  TXsheet::SoundProperties *wanted = new TXsheet::SoundProperties;
  wanted->m_frameRate              = fps;
  wanted->m_forDevice              = false;
  TSoundTrackP mixed               = sheet->makeSound(wanted);
  if (!mixed) return -2;
  const short *samples = (const short *)mixed->getRawData();
  for (int i = 0; i < mixed->getSampleCount(); ++i)
    if (samples[i]) return i;
  return -3;
}

}  // namespace

TEST(SoundFrameRate, ASoundIsAtTheTimeOfItsFrame) {
  for (double fps : {24.0, 25.0, 12.0, 23.976, 24000 / 1001.0, 29.97, 12.5})
    for (int row : {0, 1, 48, 240, 1000}) {
      const int is = clickAt(row, fps);
      ASSERT_LE(0, is) << fps << " " << row;
      EXPECT_NEAR(row / fps, is / double(sampleRate), 1.5 / sampleRate)
          << "frame " << row << " of " << fps << " in a second";
    }
}
