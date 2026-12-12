// The sound column's default output device with Qt Multimedia (step 17f of
// doc/nexttoonz_core_noqt.md, decision Q17-D): the code
// TXshSoundColumn::getOverallSoundTrack ran on macOS and Linux before, moved
// here unchanged. What the column asks when no service is set on
// TSoundOutputDevice (txshsoundcolumn.cpp). Built with Qt only.

#include "tsound.h"

#include <QAudioDeviceInfo>
#include <QAudioFormat>
#include <QList>

TSoundTrackFormat nearestQtDeviceFormat(const TSoundTrackFormat &requested) {
  TSoundTrackFormat format = requested;
  QAudioDeviceInfo info(QAudioDeviceInfo::defaultOutputDevice());
  if (info.deviceName().length() == 0)
    throw TSoundDeviceException(TSoundDeviceException::NoDevice,
                                "No device found, check QAudio backends");
  QList<int> ssrs = info.supportedSampleRates();
  if (!ssrs.contains(format.m_sampleRate)) format.m_sampleRate = 44100;
  QAudioFormat qFormat;
  qFormat.setSampleRate(format.m_sampleRate);
  switch (format.m_sampleType) {
  case TSound::INT:
    qFormat.setSampleType(QAudioFormat::SignedInt);
    break;
  case TSound::UINT:
    qFormat.setSampleType(QAudioFormat::UnSignedInt);
    break;
  case TSound::FLOAT:
    qFormat.setSampleType(QAudioFormat::Float);
    break;
  default:
    break;
  }
  qFormat.setSampleSize(format.m_bitPerSample);
  qFormat.setCodec("audio/pcm");
  qFormat.setChannelCount(format.m_channelCount);
  qFormat.setByteOrder(QAudioFormat::LittleEndian);
  if (!info.isFormatSupported((qFormat))) {
    qFormat = info.nearestFormat(qFormat);
    format.m_bitPerSample = qFormat.sampleSize();
    format.m_channelCount = qFormat.channelCount();
    format.m_sampleRate = qFormat.sampleRate();
    switch (qFormat.sampleType()) {
    case QAudioFormat::SignedInt:
      format.m_sampleType = TSound::INT;
      break;
    case QAudioFormat::UnSignedInt:
      format.m_sampleType = TSound::UINT;
      break;
    case QAudioFormat::Float:
      format.m_sampleType = TSound::FLOAT;
      break;
    default:
      break;
    }
  }
  return format;
}
