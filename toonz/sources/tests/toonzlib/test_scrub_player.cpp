// Scrubbing through the sound output service (step 17h of
// doc/nexttoonz_core_noqt.md): TXsheet::scrub() plays each snippet on the
// scrub player the service on TSoundOutputDevice makes (the build with Qt
// makes Qt Multimedia's when none is set; the manual checks hear that one).
// The snippet is the frame's samples of the xsheet's sound, each scrub
// stopping the one before.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tnzsound.h"
#include "tsound.h"
#include "toutputproperties.h"
#include "toonz/sceneproperties.h"
#include "toonz/toonzscene.h"
#include "toonz/txshcell.h"
#include "toonz/txsheet.h"
#include "toonz/txshsoundcolumn.h"
#include "toonz/txshsoundlevel.h"

#include <cmath>
#include <memory>
#include <mutex>
#include <vector>

namespace {

struct Calls {
  int made = 0, stopped = 0;
  std::vector<TINT32> played;  // sample counts
} g_calls;

class FakeScrubPlayer final : public TSoundScrubPlayer {
public:
  void play(const TSoundTrackP &snippet) override {
    stop();
    g_calls.played.push_back(snippet ? snippet->getSampleCount() : -1);
  }
  void stop() override { ++g_calls.stopped; }
};

// The device the xsheet mixes for (TSoundOutputDevice::nearestDeviceFormat):
// whatever the snippet is, so that the test needs no sound device (the Linux
// machine of the sanitizer job has none).
TSoundTrackFormat anyDevice(const TSoundTrackFormat &f) { return f; }

TSoundTrackFormat noDevice(const TSoundTrackFormat &) {
  throw TSoundDeviceException(TSoundDeviceException::NoDevice, "no device");
}

std::unique_ptr<TSoundScrubPlayer> makeFake() {
  ++g_calls.made;
  return std::make_unique<FakeScrubPlayer>();
}

}  // namespace

TEST(ScrubPlayer, TheServicesPlaysEachFramesSnippet) {
  static std::once_flag soundIo;
  std::call_once(soundIo, initSoundIo);  // the wav reader
  std::unique_ptr<ToonzScene> scene(new ToonzScene());
  scene->getProperties()->getOutputProperties()->setFrameRate(24);
  TXsheet *xsh = scene->getXsheet();
  TXshSoundLevelP level = new TXshSoundLevel(L"tone");
  level->setScene(scene.get());
  level->setFrameRate(24);
  level->loadSoundTrack(nexttoonz_test::fixturePath("extras/tone_440hz.wav"));
  ASSERT_TRUE(level->getSoundTrack());
  TXshSoundColumn *column = new TXshSoundColumn();
  for (int r = 0; r < 12; ++r)
    ASSERT_TRUE(column->setCell(r, TXshCell(level.getPointer(), TFrameId(r))));
  xsh->insertColumn(0, column);
  xsh->updateFrameCount();
  ASSERT_EQ(xsh->getFrameCount(), 12);

  g_calls = Calls();
  TSoundOutputDevice::ScrubPlayerService previous =
      TSoundOutputDevice::setScrubPlayerService(&makeFake);
  TSoundOutputDevice::DeviceFormatService previousDevice =
      TSoundOutputDevice::setDeviceFormatService(&anyDevice);
  xsh->scrub(3);
  xsh->scrub(4);
  xsh->stopScrub();
  TSoundOutputDevice::setScrubPlayerService(previous);

  EXPECT_EQ(g_calls.made, 1);  // one player for the xsheet
  ASSERT_EQ(g_calls.played.size(), 2u);
  // frame f is samples floor(f * spf) .. floor((f + 1) * spf) - 1
  TXsheet::SoundProperties *prop = new TXsheet::SoundProperties();
  TSoundTrack *st = xsh->makeSound(prop);
  TSoundOutputDevice::setDeviceFormatService(previousDevice);
  ASSERT_TRUE(st);
  const double spf = double(st->getSampleRate()) / 24;
  for (int i = 0; i < 2; ++i) {
    const int f = 3 + i;
    EXPECT_EQ(g_calls.played[i],
              TINT32(std::floor((f + 1) * spf) - std::floor(f * spf)));
  }
  // the second scrub stops the first snippet (the first had no player to
  // stop yet), each play() stops what played, stopScrub() once more
  EXPECT_EQ(g_calls.stopped, 4);
}

// With no sound device, mixing throws; the properties TXsheet::makeSound()
// was given go too (known issue 94: they leaked; LeakSanitizer in the Linux
// job sees it), and scrubbing says why on the console and plays nothing.
TEST(ScrubPlayer, NoDeviceLeavesNothingBehind) {
  static std::once_flag soundIo;
  std::call_once(soundIo, initSoundIo);
  std::unique_ptr<ToonzScene> scene(new ToonzScene());
  scene->getProperties()->getOutputProperties()->setFrameRate(24);
  TXsheet *xsh = scene->getXsheet();
  TXshSoundLevelP level = new TXshSoundLevel(L"tone");
  level->setScene(scene.get());
  level->setFrameRate(24);
  level->loadSoundTrack(nexttoonz_test::fixturePath("extras/tone_440hz.wav"));
  ASSERT_TRUE(level->getSoundTrack());
  TXshSoundColumn *column = new TXshSoundColumn();
  for (int r = 0; r < 12; ++r)
    ASSERT_TRUE(column->setCell(r, TXshCell(level.getPointer(), TFrameId(r))));
  xsh->insertColumn(0, column);
  xsh->updateFrameCount();

  g_calls = Calls();
  TSoundOutputDevice::ScrubPlayerService previous =
      TSoundOutputDevice::setScrubPlayerService(&makeFake);
  TSoundOutputDevice::DeviceFormatService previousDevice =
      TSoundOutputDevice::setDeviceFormatService(&noDevice);
  EXPECT_THROW(xsh->makeSound(new TXsheet::SoundProperties()),
               TSoundDeviceException);
  xsh->scrub(3);  // caught inside
  TSoundOutputDevice::setDeviceFormatService(previousDevice);
  TSoundOutputDevice::setScrubPlayerService(previous);
  EXPECT_EQ(g_calls.made, 0);
  EXPECT_TRUE(g_calls.played.empty());
}
