// The system's sound output (core/shell, shellsound_apple.mm) without a
// device: the engine is asked for its samples by the test, and nothing is
// heard.

#include "shell/shellsound.h"

#include <gtest/gtest.h>

#include <atomic>
#include <cmath>
#include <thread>
#include <vector>

namespace {

TSoundTrackP counting(int count, int first, int rate, int channels = 1) {
  TSoundTrackP track = TSoundTrack::create(rate, 16, channels, count, TSound::INT);
  short *samples     = (short *)track->getRawData();
  for (int i = 0; i < count; ++i)
    for (int c = 0; c < channels; ++c)
      samples[i * channels + c] = short(c ? -(first + i) : first + i);
  return track;
}

ShellSoundTake all(const TSoundTrackP &track, int at, bool isLooping) {
  ShellSoundTake take;
  take.track     = track;
  take.to        = track->getSampleCount();
  take.at        = at;
  take.isLooping = isLooping;
  return take;
}

int numberOf(float sample) { return int(std::lround(sample * 32768)); }

}  // namespace

TEST(ShellSoundOutput, GivesTheEngineEverySample) {
  ShellSoundPull pull;
  std::unique_ptr<ShellSoundOutput> output = newPulledSoundOutput(pull);
  std::vector<float> left(1024), right(1024);
  EXPECT_FALSE(pull(left.data(), right.data(), 512));
  for (int rate : {44100, 48000, 22050}) {
    SCOPED_TRACE(rate);
    output->play(all(counting(3000, 1, rate, 2), 10, false));
    for (int block = 0, next = 11; block < 4; ++block) {
      ASSERT_TRUE(pull(left.data(), right.data(), 1024));
      for (int i = 0; i < 1024; ++i, ++next) {
        const int is = next <= 3000 ? next : 0;
        ASSERT_EQ(is, numberOf(left[i])) << block << " " << i;
        ASSERT_EQ(-is, numberOf(right[i])) << block << " " << i;
      }
    }
    EXPECT_NEAR(4 * 1024. / rate, output->heard(1e12), 1e-6);
  }
  // of one channel, on both
  output->play(all(counting(3000, 1, 22050), 0, true));
  ASSERT_TRUE(pull(left.data(), right.data(), 16));
  EXPECT_EQ(5, numberOf(left[4]));
  EXPECT_EQ(5, numberOf(right[4]));
  output->stop();
  pull(left.data(), right.data(), 16);
  EXPECT_EQ(0, numberOf(left[4]));
}

// Under ThreadSanitizer
TEST(ShellSoundOutput, IsUsedWhileTheDeviceAsks) {
  ShellSoundPull pull;
  std::unique_ptr<ShellSoundOutput> output = newPulledSoundOutput(pull);
  std::atomic<bool> isOver{false};
  std::atomic<int> blocks{0};
  std::thread device([&] {
    std::vector<float> left(256), right(256);
    while (!isOver) {
      if (pull(left.data(), right.data(), 256)) ++blocks;
      std::this_thread::yield();
    }
  });
  for (int i = 0; i < 300 || blocks < 50; ++i) {
    if (i % 4 == 0) output->play(all(counting(2000, 1, i % 40 ? 44100 : 48000), 0, true));
    if (i % 4 == 1 && i % 40 != 1) output->change(all(counting(2000, 5000, 44100), 0, true));
    if (i % 4 == 2) EXPECT_LE(0, output->heard(1e12));
    if (i % 12 == 3) output->stop();
    std::this_thread::yield();
  }
  isOver = true;
  device.join();
}
