// The sound of a scene that plays in a native shell (core/shell, ShellSound):
// that the frame on screen is the one whose sound is heard, whatever happens
// meanwhile, and the part of it that is the audio thread's. No device: what
// would go to the loudspeaker is kept, with the time it would leave it at.

#include "shell_test_env.h"

#include "shell/shellsound.h"
#include "shell/shellwaveform.h"

#include "toonz/preferences.h"
#include "toonz/sceneproperties.h"
#include "toonz/soundmix.h"
#include "toonz/toonzscene.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/txshcell.h"
#include "toonz/txsheet.h"
#include "toonz/txshsoundcolumn.h"
#include "toonz/txshsoundlevel.h"
#include "toutputproperties.h"

#include "tsound_io.h"
#include "tthreadmessage.h"

#include <cmath>
#include <deque>
#include <memory>
#include <thread>
#include <vector>

using namespace shell_test;

namespace {

typedef ShellPlayback::How How;

const int sampleRate = 8000;

// Every sample says which one it is: 1, 2, 3...
TSoundTrackP counting(int count, int first = 1, int rate = sampleRate,
                      int channels = 1) {
  TSoundTrackP track =
      TSoundTrack::create(rate, 16, channels, count, TSound::INT);
  short *samples = (short *)track->getRawData();
  for (int i = 0; i < count; ++i)
    for (int c = 0; c < channels; ++c)
      samples[i * channels + c] = short(c ? -(first + i) : first + i);
  return track;
}

int numberOf(float sample) { return int(std::lround(sample * 32768)); }

ShellSoundTake take(const TSoundTrackP &track, int from, int to, int at,
                    bool isLooping) {
  ShellSoundTake t;
  t.track     = track;
  t.from      = from;
  t.to        = to;
  t.at        = at;
  t.isLooping = isLooping;
  return t;
}

std::vector<int> pull(ShellSoundVoice &voice, int count, double when = 0) {
  std::vector<float> left(count), right(count);
  float *both[] = {left.data(), right.data()};
  voice.render(both, 2, count, when);
  std::vector<int> all;
  for (float f : left) all.push_back(numberOf(f));
  return all;
}

}  // namespace

//-----------------------------------------------------------------------------
// ShellSoundVoice

TEST(ShellSoundVoice, PlaysOnceAndThenSilence) {
  ShellSoundVoice voice;
  EXPECT_EQ((std::vector<int>{0, 0}), pull(voice, 2));
  voice.play(take(counting(100), 10, 14, 12, false));
  EXPECT_EQ((std::vector<int>{13, 14, 0, 0, 0}), pull(voice, 5));
  // past the end of the track as well
  voice.play(take(counting(3), 0, 10, 1, false));
  EXPECT_EQ((std::vector<int>{2, 3, 0, 0}), pull(voice, 4));
}

TEST(ShellSoundVoice, LoopsWithoutASeamAndStops) {
  ShellSoundVoice voice;
  voice.play(take(counting(100), 10, 14, 12, true));
  EXPECT_EQ((std::vector<int>{13, 14, 11}), pull(voice, 3));
  EXPECT_EQ((std::vector<int>{12, 13, 14, 11}), pull(voice, 4));
  voice.stop();
  EXPECT_EQ((std::vector<int>{0, 0}), pull(voice, 2));
}

TEST(ShellSoundVoice, AnotherTrackGoesOnWhereItIs) {
  ShellSoundVoice voice;
  voice.play(take(counting(100), 0, 100, 0, false));
  EXPECT_EQ((std::vector<int>{1, 2, 3}), pull(voice, 3, 5));
  voice.change(take(counting(100, 1001), 0, 100, 0, false));
  EXPECT_EQ((std::vector<int>{1004, 1005}),
            pull(voice, 2, 5 + 3. / sampleRate));
  EXPECT_NEAR(5. / sampleRate, voice.heard(100), 1e-9);
  // before it began at all
  voice.play(take(counting(100), 0, 100, 50, false));
  voice.change(take(counting(100, 2001), 0, 100, 0, false));
  EXPECT_EQ((std::vector<int>{2051, 2052}), pull(voice, 2));
  // other ends
  voice.change(take(counting(100), 50, 53, 0, true));
  EXPECT_EQ((std::vector<int>{53, 51, 52, 53, 51}), pull(voice, 5));
  // nothing begins by it
  voice.stop();
  voice.change(take(counting(100), 0, 100, 0, false));
  EXPECT_EQ((std::vector<int>{0}), pull(voice, 1));
}

TEST(ShellSoundVoice, KnowsWhatIsHeard) {
  ShellSoundVoice voice;
  EXPECT_EQ(0, voice.heard(1));
  voice.play(take(counting(16000), 0, 16000, 0, false));
  EXPECT_EQ(0, voice.heard(1));
  pull(voice, 800, 10.5);  // a tenth of a second, half a second from now
  EXPECT_EQ(0, voice.heard(10));
  EXPECT_EQ(0, voice.heard(10.5));
  EXPECT_NEAR(0.05, voice.heard(10.55), 1e-9);
  pull(voice, 800, 10.6);
  EXPECT_NEAR(0.05, voice.heard(10.55), 1e-9);
  EXPECT_NEAR(0.15, voice.heard(10.65), 1e-9);
  // the device asks for nothing more: it stands still
  EXPECT_NEAR(0.2, voice.heard(12), 1e-9);
  voice.stop();
  EXPECT_EQ(0, voice.heard(12));
}

TEST(ShellSoundVoice, TwoChannelsAreTwo) {
  ShellSoundVoice voice;
  voice.play(take(counting(10, 1, sampleRate, 2), 0, 10, 0, false));
  float left[2], right[2], *both[] = {left, right};
  EXPECT_TRUE(voice.render(both, 2, 2, 0));
  EXPECT_EQ(1, numberOf(left[0]));
  EXPECT_EQ(-1, numberOf(right[0]));
  EXPECT_EQ(-2, numberOf(right[1]));
  voice.stop();
  EXPECT_FALSE(voice.render(both, 2, 2, 0));
}

// The audio thread against the main one: under ThreadSanitizer, and every
// block is of one track and in order
TEST(ShellSoundVoice, IsPlayedAndChangedWhileItRenders) {
  ShellSoundVoice voice;
  std::atomic<bool> isOver{false};
  std::atomic<int> blocks{0}, wrong{0};
  std::thread device([&] {
    std::vector<float> samples(64);
    float *one[] = {samples.data()};
    for (int i = 0; !isOver; ++i) {
      voice.render(one, 1, 64, i * 0.008);
      for (int k = 1; k < 64; ++k) {
        const int a = numberOf(samples[k - 1]), b = numberOf(samples[k]);
        // on, or back to where it loops from, or silence throughout
        if (b != a + 1 && !(b % 10000 == 1 && a % 10000 == 200) &&
            !(a == 0 && b == 0))
          ++wrong;
      }
      ++blocks;
    }
  });
  double heard = 0;
  for (int i = 0; i < 3000 || blocks < 100; ++i) {
    switch (i % 5) {
    case 0:
      voice.play(take(counting(200, 1), 0, 200, i % 200, true));
      break;
    case 1:
    case 2:
      voice.change(take(counting(200, 10001), 0, 200, 0, true));
      break;
    case 3:
      heard = voice.heard(1e9);
      EXPECT_LE(0, heard);
      break;
    default:
      if (i % 3 == 0) voice.stop();
    }
    if (i % 16 == 0) std::this_thread::yield();
  }
  isOver = true;
  device.join();
  EXPECT_EQ(0, wrong);
}

//-----------------------------------------------------------------------------
// ShellSound

namespace {

// A device: takes its samples in blocks, some time before they are heard
class TestOutput final : public ShellSoundOutput {
public:
  ShellSoundVoice voice;
  double latency = 0.03, block = 0.01;
  bool isThere = true;
  int plays = 0, changes = 0, stops = 0;
  double next = 0;
  bool isOn   = false;
  struct Sample {
    double when;
    int number;
  };
  std::deque<Sample> *all;

  explicit TestOutput(std::deque<Sample> *heard) : all(heard) {}
  void play(const ShellSoundTake &take) override {
    ++plays;
    voice.play(take);
    isOn = true;
  }
  void change(const ShellSoundTake &take) override {
    ++changes;
    voice.change(take);
  }
  void stop() override {
    ++stops;
    voice.stop();
    isOn = false;
  }
  double heard(double now) const override { return voice.heard(now); }

  void run(double now) {
    if (!isThere) {
      next = now;
      return;
    }
    for (; next <= now; next += block) {
      const int count                = int(std::lround(block * sampleRate));
      const std::vector<int> samples = pull(voice, count, next + latency);
      for (int i = 0; i < count; ++i)
        all->push_back({next + latency + double(i) / sampleRate, samples[i]});
    }
  }
};

class ShellSoundTest : public ShellTest {
public:
  std::deque<TestOutput::Sample> heard;
  TestOutput *output;
  std::unique_ptr<ShellPlayback> playback;
  std::unique_ptr<ShellSound> sound;
  double now = 1000;

  void SetUp() override {
    ShellTest::SetUp();
    asked.answer = DocumentHost::Answer::DontSave;
    Preferences::instance()->setValue(rewindAfterPlayback, false);
    playback.reset(new ShellPlayback(app, [] {}));
    output       = new TestOutput(&heard);
    output->next = now;
    sound.reset(new ShellSound(app, *playback,
                               std::unique_ptr<ShellSoundOutput>(output)));
  }
  void TearDown() override {
    playback->stop();
    sound.reset();
    playback.reset();
    Preferences::instance()->setValue(rewindAfterPlayback, true);
    ShellTest::TearDown();
  }

  ToonzScene *scene() { return app.getCurrentScene()->getScene(); }
  void setRate(double rate) {
    scene()->getProperties()->getOutputProperties()->setFrameRate(rate);
    scene()->updateSoundColumnFrameRate();
    app.getCurrentScene()->notifySceneChanged();
    app.getCurrentXsheet()->notifyXsheetSoundChanged();
  }
  double rate() {
    return scene()->getProperties()->getOutputProperties()->getFrameRate();
  }

  // a column with these seconds of a sound, whose samples count from first on
  TXshSoundColumn *addSound(int row, double seconds, int first = 1) {
    static int files = 0;
    const TFilePath path =
        scratch() + ("sound" + std::to_string(++files) + ".wav");
    TSoundTrackWriter::save(path, counting(int(seconds * sampleRate), first));
    TXshSoundLevelP level = new TXshSoundLevel(L"sound");
    level->setType(SND_XSHLEVEL);
    level->setFrameRate(rate());
    level->loadSoundTrack(path);
    TXshSoundColumn *column = new TXshSoundColumn;
    column->setVolume(1);  // (a new one has 0.4)
    xsheet()->insertColumn(xsheet()->getColumnCount(), column);
    for (int f = 0; f < level->getFrameCount(); ++f)
      column->setCell(row + f, TXshCell(level.getPointer(), TFrameId(f)));
    changed();
    return column;
  }
  void changed() {
    xsheet()->updateFrameCount();
    app.getCurrentXsheet()->notifyXsheetChanged();
    app.getCurrentXsheet()->notifyXsheetSoundChanged();
  }

  int frame() { return app.getCurrentFrame()->getFrame(); }
  void play(How how) {
    playback->play(how, sound->time(now));
    sound->time(now);
    sound->finish();
  }
  // what is heard right now, 0: nothing
  int number() {
    while (heard.size() > 1 && heard[1].when <= now + 1e-9) heard.pop_front();
    return heard.empty() || heard[0].when > now + 1e-9 ? 0 : heard[0].number;
  }

  // The player's part, every two milliseconds. The picture, unless it is held
  // up, is of the frame whose sound is heard.
  int apart     = 0;
  bool isHeldUp = false;
  std::vector<int> frames;  // that were shown
  void run(double seconds, int firstNumber = 1, int firstRow = 0) {
    const double end = now + seconds;
    while (now < end - 1e-9) {
      now += 0.002;
      output->run(now);
      const double time = sound->time(now);
      if (playback->isPlaying() && !sound->isWaiting() && !isHeldUp &&
          time >= playback->due()) {
        playback->tick(time);
        if (frames.empty() || frames.back() != frame())
          frames.push_back(frame());
      }
      const int n = number();
      if (!n || isHeldUp || !playback->isPlaying() || !sound->isSounding())
        continue;
      const double row =
          firstRow + (n - firstNumber) / double(sampleRate) * rate();
      // (two milliseconds for the step, and the edges)
      const double slack = 0.003 * rate();
      // (where it loops the picture is a step behind)
      const ShellPlayback::Range range = playback->played();
      if (row < range.from + slack && frame() == range.to) continue;
      if (row < frame() - slack || row >= frame() + 1 + slack) ++apart;
    }
  }
};

}  // namespace

TEST_F(ShellSoundTest, TheFrameIsTheOneThatIsHeard) {
  setRate(24);
  addSound(0, 2);
  play(How::Once);
  EXPECT_TRUE(sound->isWaiting());
  run(1.0);
  EXPECT_TRUE(sound->isSounding());
  EXPECT_FALSE(sound->isWaiting());
  EXPECT_EQ(0, apart);
  EXPECT_LE(22, frame());
  run(1.5);
  EXPECT_FALSE(playback->isPlaying());
  EXPECT_EQ(0, apart);
  EXPECT_EQ(47, frame());
  EXPECT_EQ(1, output->plays);
  EXPECT_EQ(1, output->stops);
  EXPECT_EQ(47u, frames.size());  // none was left out
}

TEST_F(ShellSoundTest, WaitsForHeadphonesThatAreSlow) {
  setRate(24);
  addSound(0, 2);
  output->latency = 0.4;
  play(How::Once);
  run(0.39);
  EXPECT_EQ(0, frame());
  EXPECT_TRUE(sound->isWaiting());
  run(1);
  EXPECT_EQ(0, apart);
  EXPECT_LE(22, frame());
}

TEST_F(ShellSoundTest, LoopsWithTheRangeAndFractionalRates) {
  for (double fps : {24., 23.976, 12.5}) {
    SCOPED_TRACE(fps);
    app.getCurrentFrame()->setFrame(0);
    setRate(fps);
    if (xsheet()->getColumnCount() == 0) addSound(0, 3);
    playback->setFrom(5);
    playback->setTo(16);
    play(How::Loop);
    run(0.1);
    const int before = output->plays;
    run(8);
    EXPECT_EQ(before, output->plays);
    EXPECT_EQ(0, apart);
    EXPECT_LE(5, frame());
    EXPECT_GE(16, frame());
    playback->stop();
    run(0.1);
  }
}

TEST_F(ShellSoundTest, TheSoundGoesOnWhileThePictureIsHeldUp) {
  setRate(24);
  addSound(0, 4);
  play(How::Once);
  run(0.5);
  isHeldUp = true;
  run(1.5);  // longer than what is forgiven without a sound
  isHeldUp = false;
  run(0.5);
  EXPECT_EQ(1, output->plays);
  EXPECT_EQ(0, apart);
  EXPECT_LE(57, frame());
}

TEST_F(ShellSoundTest, FollowsWhoGoesToAnotherFrameOrChangesTheRange) {
  setRate(24);
  addSound(0, 4);
  play(How::Loop);
  run(0.5);
  app.getCurrentFrame()->setFrame(60);
  run(0.1);  // (until that is heard)
  apart = 0;
  run(0.4);
  EXPECT_EQ(2, output->plays);
  EXPECT_EQ(0, apart);
  EXPECT_LE(66, frame());
  playback->setFrom(60);
  playback->setTo(80);
  run(0.1);
  apart = 0;
  run(3);
  EXPECT_EQ(0, apart);
}

TEST_F(ShellSoundTest, ASoundThatIsChangedWhileItPlays) {
  setRate(24);
  addSound(0, 4);
  play(How::Loop);
  run(0.5);
  // moved by ten frames, and the scene is longer by that: no gap
  xsheet()->getColumn(0)->getSoundColumn()->insertEmptyCells(0, 10);
  changed();
  sound->time(now);
  sound->finish();
  run(0.1, 1, 10);
  apart = 0;
  run(1, 1, 10);
  EXPECT_EQ(1, output->plays);
  EXPECT_EQ(2, output->changes);  // to the longer scene, to its sound
  EXPECT_EQ(0, apart);
  // the eye is shut: nothing sounds, the picture goes on
  const int at = frame();
  xsheet()->getColumn(0)->setCamstandVisible(false);
  changed();
  run(0.5);
  EXPECT_FALSE(sound->isSounding());
  EXPECT_EQ(0, number());
  EXPECT_NEAR(at + 12, frame(), 1);
  // and open again
  xsheet()->getColumn(0)->setCamstandVisible(true);
  changed();
  sound->time(now);
  sound->finish();
  run(0.1);
  apart = 0;
  run(0.5, 1, 10);
  EXPECT_TRUE(sound->isSounding());
  EXPECT_EQ(0, apart);
}

TEST_F(ShellSoundTest, AnotherFrameRateWhileItPlays) {
  setRate(24);
  addSound(0, 4);
  play(How::Loop);
  run(0.5);
  setRate(12);
  sound->time(now);
  sound->finish();
  run(0.1);
  apart = 0;
  run(1);
  EXPECT_TRUE(sound->isSounding());
  EXPECT_EQ(0, apart);
}

TEST_F(ShellSoundTest, SwitchedOffAndOnWhileItPlays) {
  setRate(24);
  addSound(0, 4);
  play(How::Loop);
  run(0.5);
  sound->setOn(false);
  const int at = frame();
  run(0.5);
  EXPECT_FALSE(sound->isSounding());
  EXPECT_NEAR(at + 12, frame(), 1);
  sound->setOn(true);
  run(0.1);
  apart = 0;
  run(0.5);
  EXPECT_TRUE(sound->isSounding());
  EXPECT_EQ(0, apart);
}

TEST_F(ShellSoundTest, GoesOnWithoutADevice) {
  setRate(24);
  addSound(0, 20);
  output->isThere = false;
  play(How::Loop);
  run(6);
  EXPECT_FALSE(sound->isSounding());
  const int at = frame();
  run(1);
  EXPECT_NEAR(at + 24, frame(), 1);
  // one that goes away, and is there again
  playback->stop();
  run(0.1);
  output->isThere = true;
  app.getCurrentFrame()->setFrame(0);
  play(How::Loop);
  run(1);
  EXPECT_TRUE(sound->isSounding());
  const int plays = output->plays;
  output->isThere = false;
  run(1);
  output->isThere = true;
  run(0.3);
  EXPECT_EQ(plays + 1, output->plays);
  apart = 0;
  run(1);
  EXPECT_TRUE(sound->isSounding());
  EXPECT_EQ(0, apart);
}

TEST_F(ShellSoundTest, ASceneWithoutSoundDoesNotTouchTheDevice) {
  setRate(24);
  addSound(0, 1);
  xsheet()->getColumn(0)->setCamstandVisible(false);
  changed();
  play(How::Loop);
  EXPECT_FALSE(sound->isWaiting());
  run(0.5);
  EXPECT_NEAR(12, frame(), 1);
  EXPECT_EQ(0, output->plays + output->stops);
}

TEST_F(ShellSoundTest, StopsAtOnceAndWithTheScene) {
  setRate(24);
  addSound(0, 4);
  play(How::Loop);
  run(0.5);
  playback->stop();
  sound->time(now);
  EXPECT_FALSE(sound->isSounding());
  run(0.1);
  EXPECT_EQ(0, number());
  play(How::Loop);
  run(0.5);
  ASSERT_TRUE(document.newScene());
  run(0.1);
  EXPECT_EQ(0, number());
  EXPECT_FALSE(playback->isPlaying());
}

// What the viewer lets hear is what the sheet's own mixing gives
TEST_F(ShellSoundTest, TheMixIsThatOfTheSheet) {
  setRate(23.976);
  addSound(3, 1.5);
  addSound(20, 1, 2000)->setVolume(0.4);
  addSound(0, 1, 5000)->setCamstandVisible(false);
  const SoundMix mix = SoundMix::ofViewer(*xsheet(), rate());
  EXPECT_EQ(2u, mix.columns.size());
  const TSoundTrackP ours          = mix.mix();
  TXsheet::SoundProperties *wanted = new TXsheet::SoundProperties;
  wanted->m_isPreview              = true;
  wanted->m_forDevice              = false;
  const TSoundTrackP its           = xsheet()->makeSound(wanted);
  ASSERT_TRUE(ours && its);
  ASSERT_EQ(its->getSampleCount(), ours->getSampleCount());
  ASSERT_TRUE(its->getFormat() == ours->getFormat());
  EXPECT_EQ(0, memcmp(its->getRawData(), ours->getRawData(),
                      size_t(its->getSampleCount()) * its->getSampleSize()));
}

//-----------------------------------------------------------------------------
// ShellWaveform

TEST(ShellWaveform, IsAsHighAsTheSoundIsLoud) {
  // half a second of silence, one of a wave that swells, silence again
  const int rate = 44100, count = 2 * rate;
  TSoundTrackP track = TSoundTrack::create(rate, 16, 2, count, TSound::INT);
  short *samples     = (short *)track->getRawData();
  const auto loud    = [&](double t) {
    return t < 0.5 || t >= 1.5 ? 0. : (t - 0.5) * 16000;
  };
  for (int i = 0; i < count; ++i) {
    const double t     = double(i) / rate;
    samples[2 * i]     = 0;  // (only the right one sounds)
    samples[2 * i + 1] = short(loud(t) * std::sin(2 * M_PI * 440 * t));
  }
  const ShellWaveform wave(track);
  EXPECT_EQ(0, wave.between(0, 0.45).max);
  EXPECT_EQ(0, wave.between(1.55, 3).max);
  EXPECT_NEAR(1, wave.between(0, 2).max, 3e-3);
  EXPECT_NEAR(-1, wave.between(-1, 5).min, 3e-3);
  EXPECT_EQ(0, wave.between(1, 1).max);
  // at every zoom, never less than there is, and little more
  for (double step : {0.002, 0.003, 0.01, 0.04, 0.2})
    for (double t = 0.55; t + step < 1.45; t += step) {
      float most = 0;
      for (int i = int(t * rate); i < int((t + step) * rate); ++i)
        most = std::max(most, samples[2 * i + 1] / 16000.f);
      const float is = wave.between(t, t + step).max;
      EXPECT_GE(is, most - 0.002f) << step << " at " << t;
      EXPECT_LE(is, loud(t + 1.4 * step + 0.003) / 16000 + 0.002)
          << step << " at " << t;
    }
}

TEST(ShellWaveform, OfNothingOrSilence) {
  EXPECT_EQ(0, ShellWaveform(TSoundTrackP()).between(0, 1).max);
  TSoundTrackP silence = TSoundTrack::create(8000, 16, 1, 500, TSound::INT);
  silence->blank(0, 499);
  EXPECT_EQ(0, ShellWaveform(silence).between(0, 1).max);
}

TEST(ShellWaveforms, AreCountedElsewhereAndKept) {
  ShellWaveforms all(nullptr);
  TSoundTrackP a = counting(20000), b = counting(5000);
  EXPECT_FALSE(all.of(a));
  EXPECT_FALSE(all.of(b));
  EXPECT_FALSE(all.of(TSoundTrackP()));
  all.finish();
  const std::shared_ptr<const ShellWaveform> its = all.of(a);
  ASSERT_TRUE(its && all.of(b));
  EXPECT_EQ(its, all.of(a));
  // what nobody has any more is forgotten
  TSoundTrack *was = b.getPointer();
  was->addRef();
  b = TSoundTrackP();
  all.clean();
  EXPECT_EQ(its, all.of(a));
  was->release();
}

// A program that has no dispatcher runs what is posted on the thread that
// posts it, as the tests on Linux do
TEST(ShellWaveforms, WithoutADispatcher) {
  TMainThreadDispatcher *was = TThread::mainThreadDispatcher();
  TThread::setMainThreadDispatcher(nullptr);
  int ready = 0;
  {
    ShellWaveforms all([&] { ++ready; });
    TSoundTrackP a = counting(20000), b = counting(5000);
    all.of(a);
    all.of(b);
    all.finish();
    EXPECT_TRUE(all.of(a) && all.of(b));
    EXPECT_EQ(0, ready);
  }
  TThread::setMainThreadDispatcher(was);
}
