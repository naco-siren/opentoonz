// TSoundOutputDevice over the installed sound output (tsound.h, step 13e of
// doc/nexttoonz_core_noqt.md). Without one there is no device: installed()
// is false, open() fails and nothing plays, as on a machine without an audio
// card.

#include "tsound.h"

#include <atomic>

#ifdef _WIN32
// tsound_nt.cpp: WinMM, the built-in output on Windows
const TSoundOutputBackend *winmmSoundOutputBackend();
#endif

namespace {

const TSoundOutputBackend *builtInBackend() {
#ifdef _WIN32
  return winmmSoundOutputBackend();
#else
  return nullptr;
#endif
}

std::atomic<const TSoundOutputBackend *> currentBackend{nullptr};
std::atomic<bool> backendSet{false};

const TSoundOutputBackend *backend() {
  return backendSet.load() ? currentBackend.load() : builtInBackend();
}

TSoundTrackFormat noFormat() {
  throw TSoundDeviceException(TSoundDeviceException::UnableOpenDevice,
                              "There is no sound output");
}

}  // namespace

const TSoundOutputBackend *setSoundOutputBackend(
    const TSoundOutputBackend *b) {
  const TSoundOutputBackend *previous = backend();
  currentBackend.store(b);
  backendSet.store(b != nullptr);
  return previous;
}

TSoundOutputDevice::TSoundOutputDevice() {
  if (const TSoundOutputBackend *b = backend()) m_imp = b->create();
}

TSoundOutputDevice::~TSoundOutputDevice() {}

bool TSoundOutputDevice::installed() {
  const TSoundOutputBackend *b = backend();
  return b && b->installed();
}

bool TSoundOutputDevice::open(const TSoundTrackP &st) {
  return m_imp && m_imp->open(st);
}

bool TSoundOutputDevice::close() { return m_imp && m_imp->close(); }

void TSoundOutputDevice::play(const TSoundTrackP &st, TINT32 s0, TINT32 s1,
                              bool loop, bool scrubbing) {
  if (m_imp) m_imp->play(st, s0, s1, loop, scrubbing);
}

void TSoundOutputDevice::stop() {
  if (m_imp) m_imp->stop();
}

bool TSoundOutputDevice::isPlaying() const {
  return m_imp && m_imp->isPlaying();
}

bool TSoundOutputDevice::isLooping() { return m_imp && m_imp->isLooping(); }

void TSoundOutputDevice::setLooping(bool loop) {
  if (m_imp) m_imp->setLooping(loop);
}

void TSoundOutputDevice::attach(TSoundOutputDeviceListener *listener) {
  if (m_imp) m_imp->attach(listener);
}

void TSoundOutputDevice::detach(TSoundOutputDeviceListener *listener) {
  if (m_imp) m_imp->detach(listener);
}

namespace {
std::atomic<TSoundOutputDevice::DeviceFormatService> deviceFormat{nullptr};
std::atomic<TSoundOutputDevice::ScrubPlayerService> scrubPlayer{nullptr};
}

std::unique_ptr<TSoundScrubPlayer> TSoundOutputDevice::newScrubPlayer() {
  ScrubPlayerService service = scrubPlayer.load();
  return service ? service() : nullptr;
}

TSoundOutputDevice::ScrubPlayerService
TSoundOutputDevice::setScrubPlayerService(ScrubPlayerService service) {
  return scrubPlayer.exchange(service);
}

TSoundOutputDevice::ScrubPlayerService
TSoundOutputDevice::scrubPlayerService() {
  return scrubPlayer.load();
}

TSoundTrackFormat TSoundOutputDevice::nearestDeviceFormat(
    const TSoundTrackFormat &format) {
  DeviceFormatService service = deviceFormat.load();
  return service ? service(format) : format;
}

TSoundOutputDevice::DeviceFormatService
TSoundOutputDevice::setDeviceFormatService(DeviceFormatService service) {
  return deviceFormat.exchange(service);
}

TSoundOutputDevice::DeviceFormatService
TSoundOutputDevice::deviceFormatService() {
  return deviceFormat.load();
}

TSoundTrackFormat TSoundOutputDevice::getPreferredFormat(TUINT32 sampleRate,
                                                         int channelCount,
                                                         int bitPerSample) {
  if (!m_imp) return noFormat();
  return m_imp->getPreferredFormat(sampleRate, channelCount, bitPerSample);
}

TSoundTrackFormat TSoundOutputDevice::getPreferredFormat(
    const TSoundTrackFormat &format) {
  if (!m_imp) return noFormat();
  return m_imp->getPreferredFormat(format);
}

#ifndef _WIN32
bool TSoundOutputDevice::supportsVolume() {
  return m_imp && m_imp->supportsVolume();
}

double TSoundOutputDevice::getVolume() {
  return m_imp ? m_imp->getVolume() : 0.0;
}

bool TSoundOutputDevice::setVolume(double value) {
  return m_imp && m_imp->setVolume(value);
}

void TSoundOutputDevice::prepareVolume(double volume) {
  if (m_imp) m_imp->prepareVolume(volume);
}
#else
bool TSoundOutputDevice::isAllQueuedItemsPlayed() {
  return !m_imp || m_imp->isAllQueuedItemsPlayed();
}
#endif
