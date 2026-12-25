// The sound library without Qt (step 13e of doc/nexttoonz_core_noqt.md), in
// both builds and in the iPad simulator: wav and aiff written and read back
// byte for byte; and the sound output, which the core no longer has, only the
// switch a program installs one with (tsound.h).

#include <gtest/gtest.h>

#include "tconvert.h"
#include "tfilepath.h"
#include "tnzsound.h"
#include "tsound.h"
#include "tsound_io.h"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

void registerFormats() {
  static const bool once = (initSoundIo(), true);
  (void)once;
}

std::string readBytes(const std::filesystem::path &p) {
  std::ifstream in(p, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), {});
}

// a track whose every byte comes from a fixed generator
TSoundTrackP someTrack(int sampleRate, int bits, int channels, int count,
                       int sampleType = TSound::INT) {
  TSoundTrackFormat fmt(sampleRate, bits, channels, sampleType);
  std::vector<unsigned char> bytes(size_t(count) * channels * (bits / 8));
  uint32_t seed = 3u;
  for (unsigned char &b : bytes) {
    seed = seed * 1664525u + 1013904223u;
    b    = (unsigned char)(seed >> 24);
  }
  // create() with a buffer adopts it; this one owns its own
  TSoundTrackP st = TSoundTrack::create(fmt, count);
  std::memcpy(const_cast<UCHAR *>(st->getRawData()), bytes.data(),
              bytes.size());
  return st;
}

std::filesystem::path scratch(const std::string &name) {
  std::filesystem::path dir =
      std::filesystem::temp_directory_path() / "nexttoonz_sound_noqt";
  std::filesystem::create_directories(dir);
  return dir / name;
}

TFilePath tfp(const std::filesystem::path &p) {
  return TFilePath(::to_wstring(p.string()));
}

// writes the track, reads it back, writes what was read: the samples and
// the two files are the same
void roundTrip(const std::string &ext, int sampleRate, int bits,
               int channels) {
  registerFormats();
  SCOPED_TRACE(ext + " " + std::to_string(bits) + " bits, " +
               std::to_string(channels) + " channels");
  // 8-bit samples are unsigned in wav, signed in aiff
  TSoundTrackP st =
      someTrack(sampleRate, bits, channels, 1000,
                bits == 8 && ext == "wav" ? TSound::UINT : TSound::INT);
  ASSERT_TRUE(st);
  std::filesystem::path a = scratch("a." + ext), b = scratch("b." + ext);
  ASSERT_TRUE(TSoundTrackWriter::save(tfp(a), st));

  TSoundTrackP back;
  ASSERT_TRUE(TSoundTrackReader::load(tfp(a), back));
  ASSERT_TRUE(back);
  EXPECT_EQ(back->getSampleRate(), st->getSampleRate());
  EXPECT_EQ(back->getBitPerSample(), st->getBitPerSample());
  EXPECT_EQ(back->getChannelCount(), st->getChannelCount());
  ASSERT_EQ(back->getSampleCount(), st->getSampleCount());
  EXPECT_EQ(std::memcmp(back->getRawData(), st->getRawData(),
                        size_t(st->getSampleCount()) * st->getSampleSize()),
            0);

  ASSERT_TRUE(TSoundTrackWriter::save(tfp(b), back));
  std::string bytesA = readBytes(a), bytesB = readBytes(b);
  EXPECT_FALSE(bytesA.empty());
  EXPECT_TRUE(bytesA == bytesB);
}

}  // namespace

TEST(SoundNoQt, WavRoundTrips) {
  roundTrip("wav", 44100, 16, 2);
  roundTrip("wav", 22050, 8, 1);
}

TEST(SoundNoQt, AiffRoundTrips) {
  roundTrip("aiff", 44100, 16, 2);
  roundTrip("aiff", 22050, 8, 1);
}

namespace {

struct Calls {
  int created = 0, played = 0, stopped = 0, opened = 0;
  bool playing = false;
};
Calls g_calls;

class FakeOutput final : public TSoundOutputDeviceImp {
public:
  bool open(const TSoundTrackP &) override { return ++g_calls.opened, true; }
  bool close() override { return true; }
  void play(const TSoundTrackP &, TINT32, TINT32, bool, bool) override {
    ++g_calls.played;
    g_calls.playing = true;
  }
  void stop() override {
    ++g_calls.stopped;
    g_calls.playing = false;
  }
  bool isPlaying() const override { return g_calls.playing; }
  bool isLooping() override { return false; }
  void setLooping(bool) override {}
  void attach(TSoundOutputDeviceListener *) override {}
  void detach(TSoundOutputDeviceListener *) override {}
  TSoundTrackFormat getPreferredFormat(TUINT32 rate, int channels,
                                       int bits) override {
    return TSoundTrackFormat(rate, bits, channels, TSound::INT);
  }
  TSoundTrackFormat getPreferredFormat(const TSoundTrackFormat &f) override {
    return f;
  }
};

bool fakeInstalled() { return true; }
std::shared_ptr<TSoundOutputDeviceImp> fakeCreate() {
  ++g_calls.created;
  return std::make_shared<FakeOutput>();
}
const TSoundOutputBackend kFake = {&fakeInstalled, &fakeCreate};

}  // namespace

#ifndef _WIN32  // there, WinMM is built in
TEST(SoundOutput, WithoutOneNothingPlays) {
  EXPECT_FALSE(TSoundOutputDevice::installed());
  TSoundOutputDevice device;
  TSoundTrackP st = someTrack(44100, 16, 2, 100);
  EXPECT_FALSE(device.open(st));
  device.play(st, 0, 99);
  EXPECT_FALSE(device.isPlaying());
  EXPECT_THROW(device.getPreferredFormat(44100, 2, 16), TSoundDeviceException);
}
#endif

TEST(SoundOutput, TheInstalledOnePlays) {
  g_calls                             = Calls();
  const TSoundOutputBackend *previous = setSoundOutputBackend(&kFake);
  {
    EXPECT_TRUE(TSoundOutputDevice::installed());
    TSoundOutputDevice device;
    EXPECT_EQ(g_calls.created, 1);
    TSoundTrackP st = someTrack(44100, 16, 2, 100);
    EXPECT_TRUE(device.open(st));
    device.play(st, 0, 99);
    EXPECT_TRUE(device.isPlaying());
    device.stop();
    EXPECT_FALSE(device.isPlaying());
    EXPECT_EQ(device.getPreferredFormat(22050, 1, 8).m_sampleRate, 22050u);
  }
  EXPECT_EQ(g_calls.played, 1);
  EXPECT_EQ(g_calls.stopped, 1);
  EXPECT_EQ(setSoundOutputBackend(nullptr), &kFake);
  EXPECT_EQ(setSoundOutputBackend(nullptr), previous);
}

// The default output device's format (step 17f, decision Q17-D): without a
// service the format asked for itself, never an exception; with one, what
// it gives.
namespace {
TSoundTrackFormat halfRate(const TSoundTrackFormat &f) {
  TSoundTrackFormat r = f;
  r.m_sampleRate /= 2;
  return r;
}
}  // namespace

TEST(SoundOutput, DeviceFormatIsTheServicesOrUnchanged) {
  TSoundOutputDevice::DeviceFormatService previous =
      TSoundOutputDevice::setDeviceFormatService(nullptr);
  const TSoundTrackFormat asked(96000, 24, 2, TSound::INT);
  TSoundTrackFormat got = TSoundOutputDevice::nearestDeviceFormat(asked);
  EXPECT_EQ(got.m_sampleRate, 96000u);
  EXPECT_EQ(got.m_bitPerSample, 24);
  EXPECT_EQ(got.m_channelCount, 2);
  EXPECT_EQ(TSoundOutputDevice::setDeviceFormatService(&halfRate), nullptr);
  EXPECT_EQ(TSoundOutputDevice::deviceFormatService(), &halfRate);
  got = TSoundOutputDevice::nearestDeviceFormat(asked);
  EXPECT_EQ(got.m_sampleRate, 48000u);
  EXPECT_EQ(got.m_bitPerSample, 24);
  EXPECT_EQ(TSoundOutputDevice::setDeviceFormatService(previous), &halfRate);
}

// The scrub player (step 17h): none without a service, the service's with.
namespace {
int g_scrubPlayers = 0;
class NoScrub final : public TSoundScrubPlayer {
public:
  void play(const TSoundTrackP &) override {}
  void stop() override {}
};
std::unique_ptr<TSoundScrubPlayer> makeNoScrub() {
  ++g_scrubPlayers;
  return std::make_unique<NoScrub>();
}
}  // namespace

TEST(SoundOutput, ScrubPlayerIsTheServicesOrNone) {
  TSoundOutputDevice::ScrubPlayerService previous =
      TSoundOutputDevice::setScrubPlayerService(nullptr);
  EXPECT_FALSE(TSoundOutputDevice::newScrubPlayer());
  EXPECT_EQ(TSoundOutputDevice::setScrubPlayerService(&makeNoScrub), nullptr);
  EXPECT_EQ(TSoundOutputDevice::scrubPlayerService(), &makeNoScrub);
  EXPECT_TRUE(TSoundOutputDevice::newScrubPlayer());
  EXPECT_EQ(g_scrubPlayers, 1);
  EXPECT_EQ(TSoundOutputDevice::setScrubPlayerService(previous), &makeNoScrub);
}
