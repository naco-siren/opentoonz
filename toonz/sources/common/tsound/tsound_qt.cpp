

// The desktop's sound output, Qt Multimedia (tsound.h's TSoundOutputDeviceImp,
// step 13e of doc/nexttoonz_core_noqt.md): built by toonzqt since 13e (before,
// tnzcore), installed by the application (installQtSoundOutput()). The file
// stays where it was, as in step 8c. Recording (TSoundInputDevice), which
// nothing used, was removed in 13e.

#include "toonzqt/qtsoundoutput.h"

#include "tsound_t.h"
#include "texception.h"
#include "tthread.h"
#include "tthreadmessage.h"

#include <errno.h>
#include <unistd.h>
#include <queue>
#include <set>

#include <QPointer>
#include <QByteArray>
#include <QAudioFormat>
#include <QIODevice>
#include <QAudioOutput>

using namespace std;

//==============================================================================

class QtSoundOutput: public std::enable_shared_from_this<QtSoundOutput> {
private:
  TThread::Mutex m_mutex;

  double m_volume;
  bool m_looping;

  qint64 m_bytesSent;
  qint64 m_bufferIndex;

  QByteArray m_buffer;
  QPointer<QAudioOutput> m_audioOutput;
  QIODevice *m_audioBuffer;

public:
  std::set<TSoundOutputDeviceListener *> m_listeners;

  QtSoundOutput()
      : m_volume(0.5)
      , m_looping(false)
      , m_bytesSent(0)
      , m_bufferIndex(0)
      , m_audioBuffer() {}

private:
  void reset() {
    if (m_audioOutput) {
      m_audioOutput->reset();
      m_audioBuffer = m_audioOutput->start();
      m_bytesSent = 0;
    }
  }

  void sendBuffer() {
    TThread::MutexLocker lock(&m_mutex);

    if (!m_audioOutput) return;
    if (!m_buffer.size()) return;
    if ( m_audioOutput->error() != QAudio::NoError
      && m_audioOutput->error() != QAudio::UnderrunError )
    {
      stop();
      std::cerr << "error " << m_audioOutput->error() << std::endl;
      return;
    }

    bool looping = isLooping();
    qint64 bytesRemain = m_audioOutput->bytesFree();
    while(bytesRemain > 0) {
      qint64 bytesCount = m_buffer.size() - m_bufferIndex;
      if (bytesCount <= 0) {
        if (!looping) break;
        m_bufferIndex = 0;
      }
      if (bytesCount > bytesRemain) bytesCount = bytesRemain;

      m_audioBuffer->write(m_buffer.data() + m_bufferIndex, bytesCount);

      bytesRemain -= bytesCount;
      m_bufferIndex += bytesCount;
      m_bytesSent += bytesCount;
    }
  }

public:
  double getVolume() {
    TThread::MutexLocker lock(&m_mutex);
    return m_volume;
  }

  bool isLooping() {
    TThread::MutexLocker lock(&m_mutex);
    return m_looping;
  }

  void prepareVolume(double x) {
    TThread::MutexLocker lock(&m_mutex);
    m_volume = x;
  }

  bool isPlaying() {
    TThread::MutexLocker lock(&m_mutex);
    return m_audioOutput
        && m_buffer.size()
        && ( isLooping()
          || m_bufferIndex < m_buffer.size()
          /*|| m_audioOutput->state() == QAudio::ActiveState*/ );
  }

  void setVolume(double x) {
    TThread::MutexLocker lock(&m_mutex);
    m_volume = x;
    if (m_audioOutput) m_audioOutput->setVolume(m_volume);
  }

  void setLooping(bool x) {
    TThread::MutexLocker lock(&m_mutex);
    if (m_looping != x) {
      m_looping = x;
      if (m_audioOutput) {
        /* audio buffer too small, so optimization not uses
        qint64 bufferSize = m_buffer.size();
        if (!m_looping && bufferSize > 0) {
          qint64 processedBytes =
            m_audioOutput->format().bytesForDuration(
              m_audioOutput->processedUSecs() );
          qint64 extraBytesSend = m_bytesSent - processedBytes;
          if (extraBytesSend > m_bufferIndex) {
            // remove extra loops from audio buffer
            m_bufferIndex -= extraBytesSend % bufferSize;
            if (m_bufferIndex < 0) m_bufferIndex += bufferSize;
            reset();
          }
        }
        */
        sendBuffer();
      }
    }
  }

  void stop() {
    TThread::MutexLocker lock(&m_mutex);
    //reset(); audio buffer too small, so optimization not uses
    m_buffer.clear();
    m_bufferIndex = 0;
  }

  void play(const TSoundTrackP &st, TINT32 s0, TINT32 s1, bool loop, bool scrubbing) {
    TThread::MutexLocker lock(&m_mutex);

    QAudioFormat format;
    format.setSampleSize(st->getBitPerSample());
    format.setCodec("audio/pcm");
    format.setChannelCount(st->getChannelCount());
    format.setByteOrder(QAudioFormat::LittleEndian);
    switch (st->getSampleType()) {
    case TSound::INT:
      format.setSampleType(QAudioFormat::SignedInt);
      break;
    case TSound::UINT:
      format.setSampleType(QAudioFormat::UnSignedInt);
      break;
    case TSound::FLOAT:
      format.setSampleType(QAudioFormat::Float);
      break;
    }
    format.setSampleRate(st->getSampleRate());

    QAudioDeviceInfo info(QAudioDeviceInfo::defaultOutputDevice());
    if (!info.isFormatSupported((format)))
      format = info.nearestFormat(format);

    qint64 totalPacketCount = s1 - s0;
    qint64 fileByteCount    = (s1 - s0)*st->getSampleSize();
    m_buffer.resize(fileByteCount);
    memcpy(m_buffer.data(), st->getRawData() + s0*st->getSampleSize(), fileByteCount);
    m_bufferIndex = 0;

    m_looping = loop;
    if (!m_audioOutput || m_audioOutput->format() != format) {
      if (m_audioOutput) m_audioOutput->stop();
      m_audioOutput = new QAudioOutput(format);
      m_audioOutput->setVolume(m_volume);

      // audio buffer size
      qint64 audioBufferSize = format.bytesForDuration(100000);
      m_audioOutput->setBufferSize(audioBufferSize);
      m_audioOutput->setNotifyInterval(50);
      QObject::connect(m_audioOutput.data(), &QAudioOutput::notify, [=](){ sendBuffer(); });

      reset();
    }/* audio buffer too small, so optimization not uses
    else {
      // if less than 0.1 sec of data in audio buffer,
      // then just sent next portion of data
      // else reset audio buffer before
      qint64 sentUSecs = format.durationForBytes(m_bytesSent);
      qint64 processedUSecs = m_audioOutput->processedUSecs();
      if (sentUSecs - processedUSecs > 100000ll)
        reset();
    }
    */

    sendBuffer();
  }
};

//==============================================================================

namespace {

// What TSoundOutputDevice's members did here before step 13e, on the
// QtSoundOutput above.
class QtSoundOutputDevice final : public TSoundOutputDeviceImp {
  std::shared_ptr<QtSoundOutput> m_imp;

public:
  QtSoundOutputDevice() : m_imp(new QtSoundOutput) {}
  ~QtSoundOutputDevice() {
    stop();
    close();
  }

  bool open(const TSoundTrackP &st) override { return true; }

  bool close() override {
    stop();
    return true;
  }

  void prepareVolume(double volume) override { m_imp->prepareVolume(volume); }

  void play(const TSoundTrackP &st, TINT32 s0, TINT32 s1, bool loop,
            bool scrubbing) override {
    int lastSample = st->getSampleCount() - 1;
    notLessThan(0, s0);
    notLessThan(0, s1);

    notMoreThan(lastSample, s0);
    notMoreThan(lastSample, s1);

    if (s0 > s1) {
#ifdef DEBUG
      cout << "s0 > s1; reorder" << endl;
#endif
      swap(s0, s1);
    }

    m_imp->play(st, s0, s1, loop, scrubbing);
  }

  void stop() override { m_imp->stop(); }

  void attach(TSoundOutputDeviceListener *listener) override {
    m_imp->m_listeners.insert(listener);
  }

  void detach(TSoundOutputDeviceListener *listener) override {
    m_imp->m_listeners.erase(listener);
  }

  double getVolume() override { return m_imp->getVolume(); }

  bool setVolume(double volume) override {
    m_imp->setVolume(volume);
    return true;
  }

  bool supportsVolume() override { return true; }

  bool isPlaying() const override { return m_imp->isPlaying(); }

  bool isLooping() override { return m_imp->isLooping(); }

  void setLooping(bool loop) override { m_imp->setLooping(loop); }

  TSoundTrackFormat getPreferredFormat(TUINT32 sampleRate, int channelCount,
                                       int bitPerSample) override {
    TSoundTrackFormat fmt(sampleRate, bitPerSample, channelCount, true);
    return fmt;
  }

  TSoundTrackFormat getPreferredFormat(
      const TSoundTrackFormat &format) override {
    return getPreferredFormat(format.m_sampleRate, format.m_channelCount,
                              format.m_bitPerSample);
  }
};

bool qtInstalled() { return true; }

std::shared_ptr<TSoundOutputDeviceImp> qtCreate() {
  return std::make_shared<QtSoundOutputDevice>();
}

const TSoundOutputBackend qtBackend = {&qtInstalled, &qtCreate};

}  // namespace

void installQtSoundOutput() { setSoundOutputBackend(&qtBackend); }
