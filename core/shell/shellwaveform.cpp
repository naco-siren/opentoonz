#include "shell/shellwaveform.h"

#include "tthreadmessage.h"

#include <algorithm>
#include <cmath>

namespace {

void add(ShellWaveform::Extremes &all, const ShellWaveform::Extremes &one) {
  all.min = std::min(all.min, one.min);
  all.max = std::max(all.max, one.max);
}

}  // namespace

// Silence is always between the two: a sound whose middle is not 0 is drawn
// from there, as the Qt application does
ShellWaveform::Extremes ShellWaveform::read(TINT32 from, TINT32 to) const {
  Extremes all;
  for (int c = 0; c < m_track->getChannelCount(); ++c) {
    double min = 0, max = 0;
    m_track->getMinMaxPressure(from, to - 1, TSound::Channel(c), min, max);
    add(all, {float(min), float(max)});
  }
  return all;
}

ShellWaveform::ShellWaveform(const TSoundTrackP &track,
                             const std::atomic<bool> *isCancelled)
    : m_track(track) {
  const TINT32 count = m_track ? m_track->getSampleCount() : 0;
  if (count <= 0) return;
  std::vector<Extremes> level;
  level.reserve(count / finest + 1);
  for (TINT32 at = 0; at < count; at += std::min<TINT32>(finest, count - at)) {
    if (isCancelled && *isCancelled) return;
    level.push_back(read(at, at + std::min<TINT32>(finest, count - at)));
  }
  while (level.size() > 4) {
    std::vector<Extremes> next((level.size() + 3) / 4);
    for (size_t i = 0; i < level.size(); ++i) add(next[i / 4], level[i]);
    m_levels.push_back(std::move(level));
    level = std::move(next);
  }
  Extremes all;
  for (const Extremes &one : level) add(all, one);
  m_levels.push_back(std::move(level));
  const float loudest = std::max(-all.min, all.max);
  if (loudest > 0) m_scale = 1 / loudest;
}

ShellWaveform::Extremes ShellWaveform::between(double from, double to) const {
  Extremes all;
  if (m_scale <= 0) return all;
  const double rate = m_track->getSampleRate(),
               last = m_track->getSampleCount();
  const double s0 = std::max(0., from * rate), s1 = std::min(last, to * rate);
  if (!(s0 < s1)) return all;
  const double span = s1 - s0;
  if (span < 8 * finest) {
    const TINT32 first = TINT32(s0);
    all = read(first, std::max(first + 1, TINT32(std::ceil(s1))));
  } else {
    // as fine as an eighth of what is asked for
    size_t level = 0;
    double each  = finest;
    while (level + 1 < m_levels.size() && 4 * each * 8 <= span)
      ++level, each *= 4;
    const std::vector<Extremes> &its = m_levels[level];
    const size_t end = std::min(its.size(), size_t(std::ceil(s1 / each)));
    for (size_t i = size_t(s0 / each); i < end; ++i) add(all, its[i]);
  }
  all.min *= m_scale;
  all.max *= m_scale;
  return all;
}

//=============================================================================

struct ShellWaveforms::Work {
  TSoundTrackP track;
  std::shared_ptr<const ShellWaveform> waveform;  // once it is done
  std::atomic<bool> isCancelled{false}, isDone{false};
  std::thread thread;
  ~Work() {
    isCancelled = true;
    if (thread.joinable()) thread.join();
  }
};

ShellWaveforms::ShellWaveforms(std::function<void()> ready)
    : m_ready(std::move(ready)) {}

ShellWaveforms::~ShellWaveforms() {}

std::shared_ptr<const ShellWaveform> ShellWaveforms::of(
    const TSoundTrackP &track) {
  if (!track) return nullptr;
  const auto found = m_all.find(track.getPointer());
  if (found != m_all.end()) return found->second.second;
  m_all[track.getPointer()].first = track;
  goOn();
  return nullptr;
}

// One after the other
void ShellWaveforms::goOn() {
  if (m_work) {
    if (!m_work->isDone) return;
    const auto found = m_all.find(m_work->track.getPointer());
    if (found != m_all.end()) found->second.second = m_work->waveform;
    m_work.reset();
  }
  for (const auto &one : m_all) {
    if (one.second.second) continue;
    m_work.reset(new Work);
    m_work->track            = one.second.first;
    Work *work               = m_work.get();
    std::weak_ptr<int> alive = m_lifetime;
    work->thread             = std::thread([this, work, alive] {
      work->waveform =
          std::make_shared<ShellWaveform>(work->track, &work->isCancelled);
      work->isDone = true;
      TThread::mainThreadDispatcher()->post([this, alive] {
        // (in a program without a dispatcher this is still the other thread,
        // which cannot wait for itself: finish() takes it then)
        if (alive.expired() || !TThread::isMainThread()) return;
        goOn();
        if (m_ready) m_ready();
      });
    });
    return;
  }
}

void ShellWaveforms::clean() {
  for (auto it = m_all.begin(); it != m_all.end();) {
    // this map's, and the waveform's
    const long mine   = it->second.second ? 2 : 1;
    const bool isUsed = it->second.first->getRefCount() > mine ||
                        (m_work && m_work->track.getPointer() == it->first);
    it                = isUsed ? std::next(it) : m_all.erase(it);
  }
}

void ShellWaveforms::finish() {
  goOn();
  while (m_work) {
    std::this_thread::yield();
    goOn();
  }
}
