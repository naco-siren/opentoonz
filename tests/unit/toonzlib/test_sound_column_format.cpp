// The format a sound column mixes its sound in (step 17a of
// doc/nexttoonz_core_noqt.md, for Q17-D): outside Windows it is changed to
// what the default output device supports (QAudioDeviceInfo), and the same
// format went into rendered movies (TXsheet::makeSound) until known issue 93
// was fixed: for a file the device is not asked. 17f moves the device query into
// the sound output service (TSoundOutputDevice::nearestDeviceFormat; with
// none set the column asks Qt as before, txshsoundcolumn_qt.cpp); this test
// checks that the column's format is
// the one the device gives, computed here the way the column does today,
// on whatever device the machine has (no device: both throw NoDevice).

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tnzsound.h"
#include "tconvert.h"
#include "tsound.h"
#include "toonz/txshcell.h"
#include "toonz/txshsoundcolumn.h"
#include "toonz/txshsoundlevel.h"

#ifndef _WIN32
#include <QAudioDeviceInfo>
#include <QAudioFormat>
#endif

#include <mutex>
#include <string>
#include <vector>

namespace {

std::string text(const TSoundTrackFormat &f) {
  return std::to_string(f.m_sampleRate) + "/" +
         std::to_string(f.m_bitPerSample) + "/" +
         std::to_string(f.m_channelCount) + "/" + std::to_string(f.m_sampleType);
}

// What the device makes of a requested format (txshsoundcolumn.cpp before
// 17f; Windows only caps the sample rate).
std::string expected(TSoundTrackFormat format) {
#ifdef _WIN32
  if (format.m_sampleRate > 48000) format.m_sampleRate = 48000;
  return text(format);
#else
  QAudioDeviceInfo info(QAudioDeviceInfo::defaultOutputDevice());
  if (info.deviceName().length() == 0) return "NoDevice";
  if (!info.supportedSampleRates().contains(format.m_sampleRate))
    format.m_sampleRate = 44100;
  QAudioFormat q;
  q.setSampleRate(format.m_sampleRate);
  q.setSampleType(format.m_sampleType == TSound::UINT
                      ? QAudioFormat::UnSignedInt
                      : format.m_sampleType == TSound::FLOAT
                            ? QAudioFormat::Float
                            : QAudioFormat::SignedInt);
  q.setSampleSize(format.m_bitPerSample);
  q.setCodec("audio/pcm");
  q.setChannelCount(format.m_channelCount);
  q.setByteOrder(QAudioFormat::LittleEndian);
  if (!info.isFormatSupported(q)) {
    q                     = info.nearestFormat(q);
    format.m_bitPerSample = q.sampleSize();
    format.m_channelCount = q.channelCount();
    format.m_sampleRate   = q.sampleRate();
    if (q.sampleType() == QAudioFormat::SignedInt)
      format.m_sampleType = TSound::INT;
    else if (q.sampleType() == QAudioFormat::UnSignedInt)
      format.m_sampleType = TSound::UINT;
    else if (q.sampleType() == QAudioFormat::Float)
      format.m_sampleType = TSound::FLOAT;
  }
  return text(format);
#endif
}

}  // namespace

TEST(SoundColumnFormat, IsWhatTheOutputDeviceGives) {
  static std::once_flag soundIo;
  std::call_once(soundIo, initSoundIo);  // the wav reader
  TXshSoundLevelP level = new TXshSoundLevel(L"tone");
  level->setFrameRate(24);
  level->loadSoundTrack(nexttoonz_test::fixturePath("extras/tone_440hz.wav"));
  ASSERT_TRUE(level->getSoundTrack());
  TXshSoundColumn column;
  for (int r = 0; r < 12; ++r)
    ASSERT_TRUE(column.setCell(r, TXshCell(level.getPointer(), TFrameId(r))));
  const std::vector<TSoundTrackFormat> requests = {
      TSoundTrackFormat(44100, 16, 1, TSound::INT),
      TSoundTrackFormat(22050, 16, 2, TSound::INT),
      TSoundTrackFormat(96000, 24, 2, TSound::INT),
      TSoundTrackFormat(11025, 8, 1, TSound::UINT),
      TSoundTrackFormat(48000, 16, 2, TSound::INT),
      TSoundTrackFormat(12345, 16, 1, TSound::INT)};
  for (const TSoundTrackFormat &r : requests) {
    std::string got;
    try {
      TSoundTrackP mix = column.getOverallSoundTrack(0, 10, 24, r);
      got              = mix ? text(mix->getFormat()) : "null";
    } catch (TSoundDeviceException &) {
      got = "NoDevice";
    } catch (TException &e) {
      got = "exception " + ::to_string(e.getMessage());
    } catch (...) {
      got = "exception";
    }
    EXPECT_EQ(got, expected(r)) << "requested " << text(r);
  }
}

#ifndef _WIN32
// Since 17f: a service set on TSoundOutputDevice is what the column asks
// (the iPad's, the build without Qt's); Windows does not ask.
namespace {
TSoundTrackFormat fixedDevice(const TSoundTrackFormat &f) {
  TSoundTrackFormat r = f;
  r.m_sampleRate      = 32000;
  r.m_channelCount    = 2;
  return r;
}
}  // namespace

TEST(SoundColumnFormat, IsTheServicesWhenOneIsSet) {
  static std::once_flag soundIo;
  std::call_once(soundIo, initSoundIo);
  TXshSoundLevelP level = new TXshSoundLevel(L"tone");
  level->setFrameRate(24);
  level->loadSoundTrack(nexttoonz_test::fixturePath("extras/tone_440hz.wav"));
  ASSERT_TRUE(level->getSoundTrack());
  TXshSoundColumn column;
  for (int r = 0; r < 12; ++r)
    ASSERT_TRUE(column.setCell(r, TXshCell(level.getPointer(), TFrameId(r))));
  TSoundOutputDevice::DeviceFormatService previous =
      TSoundOutputDevice::setDeviceFormatService(&fixedDevice);
  TSoundTrackP mix = column.getOverallSoundTrack(
      0, 10, 24, TSoundTrackFormat(44100, 16, 1, TSound::INT));
  TSoundOutputDevice::setDeviceFormatService(previous);
  ASSERT_TRUE(mix);
  EXPECT_EQ(text(mix->getFormat()), "32000/16/2/1");
}

// Known issue 93: for a file (a rendered movie, an exported sound track) the
// device is not asked: the format asked for, or the level's. The mix of
// the columns for a file has the level's format whatever the device
// (TXsheet::makeSound with m_forDevice false, as MovieRenderer asks).
TEST(SoundColumnFormat, ForAFileTheDeviceIsNotAsked) {
  static std::once_flag soundIo;
  std::call_once(soundIo, initSoundIo);
  TXshSoundLevelP level = new TXshSoundLevel(L"tone");
  level->setFrameRate(24);
  level->loadSoundTrack(nexttoonz_test::fixturePath("extras/tone_440hz.wav"));
  ASSERT_TRUE(level->getSoundTrack());
  TXshSoundColumn column;
  for (int r = 0; r < 12; ++r)
    ASSERT_TRUE(column.setCell(r, TXshCell(level.getPointer(), TFrameId(r))));
  TSoundOutputDevice::DeviceFormatService previous =
      TSoundOutputDevice::setDeviceFormatService(&fixedDevice);
  TSoundTrackP asked = column.getOverallSoundTrack(
      0, 10, 24, TSoundTrackFormat(44100, 16, 1, TSound::INT), false);
  TSoundTrackP mix = column.mixingTogether({&column}, 0, 10, 24, false);
  TSoundTrackP played = column.mixingTogether({&column}, 0, 10, 24, true);
  TSoundOutputDevice::setDeviceFormatService(previous);
  ASSERT_TRUE(asked && mix && played);
  EXPECT_EQ(text(asked->getFormat()), "44100/16/1/1");
  TSoundTrackFormat own = level->getSoundTrack()->getFormat();
  if (own.m_bitPerSample == 8)
    own.m_bitPerSample = 16, own.m_sampleType = TSound::INT;
  EXPECT_EQ(text(mix->getFormat()), text(own));
  EXPECT_EQ(played->getSampleRate(), 32000u);
}
#endif
