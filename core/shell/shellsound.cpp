#include "shell/shellsound.h"

#include "toonz/toonzscene.h"
#include "toonz/txsheet.h"

#include "tsop.h"

#include <algorithm>
#include <cmath>
#include <future>

//=============================================================================
// ShellSoundVoice

// Made and freed by the main thread; in between it is the device's
struct ShellSoundVoice::Order {
  enum class Kind { Play, Change, Stop } kind;
  unsigned number = 0;
  ShellSoundTake take;
  const short *samples = nullptr;
  TINT32 count         = 0;
  int channels         = 1;
  double rate          = 1;
  Order *next          = nullptr;
};

ShellSoundVoice::ShellSoundVoice() {}

ShellSoundVoice::~ShellSoundVoice() {
  drop(m_playing);
  drop(m_next.exchange(nullptr));
  drop(m_done.exchange(nullptr));
}

void ShellSoundVoice::drop(Order *orders) {
  while (orders) {
    Order *next = orders->next;
    delete orders;
    orders = next;
  }
}

void ShellSoundVoice::put(Order *order) {
  drop(m_done.exchange(nullptr));
  if (const TSoundTrack *track = order->take.track.getPointer()) {
    order->samples  = reinterpret_cast<const short *>(track->getRawData());
    order->count    = track->getSampleCount();
    order->channels = track->getChannelCount();
    order->rate     = track->getSampleRate();
  }
  Order *notTaken = m_next.exchange(nullptr);
  // a change of what is only about to be played
  if (notTaken && order->kind == Order::Kind::Change &&
      notTaken->kind != Order::Kind::Change) {
    if (notTaken->kind == Order::Kind::Play) {
      const TINT32 at    = notTaken->take.at;
      notTaken->take     = order->take;
      notTaken->take.at  = at;
      notTaken->samples  = order->samples;
      notTaken->count    = order->count;
      notTaken->channels = order->channels;
    }
    std::swap(notTaken, order);
  }
  drop(notTaken);
  m_next.store(order);
}

void ShellSoundVoice::play(const ShellSoundTake &take) {
  Order *order  = new Order;
  order->kind   = Order::Kind::Play;
  order->number = ++m_number;
  order->take   = take;
  put(order);
}

void ShellSoundVoice::change(const ShellSoundTake &take) {
  Order *order  = new Order;
  order->kind   = Order::Kind::Change;
  order->number = m_number;
  order->take   = take;
  put(order);
}

void ShellSoundVoice::stop() {
  Order *order  = new Order;
  order->kind   = Order::Kind::Stop;
  order->number = ++m_number;
  put(order);
}

double ShellSoundVoice::heard(double now) const {
  for (;;) {
    const unsigned edits = m_edits.load();
    if (edits & 1) {
      std::this_thread::yield();
      continue;
    }
    const unsigned number = m_renderedNumber.load();
    const double from = m_renderedFrom.load(), to = m_renderedTo.load(),
                 when = m_renderedWhen.load();
    if (m_edits.load() != edits) continue;
    if (number != m_number) return 0;
    // (before this block it was the one before: as long as it was on time)
    return std::max(0., std::min(to, from + now - when));
  }
}

bool ShellSoundVoice::render(float *const *channels, int channelCount,
                             int count, double when) {
  const auto done = [this](Order *order) {
    if (!order) return;
    order->next = m_done.load();
    while (!m_done.compare_exchange_weak(order->next, order)) {
    }
  };
  if (Order *next = m_next.exchange(nullptr)) {
    switch (next->kind) {
    case Order::Kind::Play:
      m_at     = next->take.at;
      m_played = 0;
      break;
    case Order::Kind::Change:
      if (!m_playing || m_playing->kind != Order::Kind::Play) {
        done(next);
        next = nullptr;
        break;
      }
      next->kind = Order::Kind::Play;
      break;
    case Order::Kind::Stop:
      break;
    }
    if (next) {
      done(m_playing);
      m_playing = next;
    }
  }

  const Order *now = m_playing;
  const bool isOn  = now && now->kind == Order::Kind::Play;
  if (!isOn) {
    for (int c = 0; c < channelCount; ++c)
      std::fill(channels[c], channels[c] + count, 0.0f);
    return false;
  }

  for (int i = 0; i < count; ++i) {
    if (m_at >= now->take.to && now->take.isLooping &&
        now->take.from < now->take.to)
      m_at = now->take.from;
    const bool isThere = m_at >= 0 && m_at < now->count && m_at < now->take.to;
    for (int c = 0; c < channelCount; ++c)
      channels[c][i] = isThere ? now->samples[size_t(m_at) * now->channels +
                                              std::min(c, now->channels - 1)] /
                                     32768.0f
                               : 0.0f;
    if (m_at < now->take.to) ++m_at;
  }
  const double from = m_played / now->rate;
  m_played += count;
  m_edits.fetch_add(1);
  m_renderedNumber.store(now->number);
  m_renderedFrom.store(from);
  m_renderedTo.store(m_played / now->rate);
  m_renderedWhen.store(when);
  m_edits.fetch_add(1);
  return true;
}

//=============================================================================
// ShellSound

namespace {
// Seconds of the system's
const double longestMix        = 1;    // that the picture waits for
const double longestStandstill = 0.7;  // of the device, then without
const double longestBeginning  = 2.5;  // (headphones without a wire)
}  // namespace

struct ShellSound::Work {
  SoundMix mix;
  std::atomic<bool> isCancelled{false}, isDone{false};
  TSoundTrackP track;  // once it is done
  std::thread thread;

  explicit Work(const SoundMix &wanted) : mix(wanted) {
    thread = std::thread([this] {
      try {
        track = mix.mix(&isCancelled);
        if (track) {
          TSoundTrackFormat format = track->getFormat();
          if (format.m_bitPerSample != 16) {
            format.m_bitPerSample = 16;
            format.m_sampleType   = TSound::INT;
            track                 = TSop::convert(track, format);
          }
        }
      } catch (...) {  // (no memory for it)
        track = TSoundTrackP();
      }
      isDone = true;
    });
  }
  ~Work() {
    isCancelled = true;
    thread.join();
  }
};

ShellSound::ShellSound(ShellApplication &app, ShellPlayback &playback,
                       std::unique_ptr<ShellSoundOutput> output)
    : m_app(app), m_playback(playback), m_output(std::move(output)) {
  // (whatever has changed: look() compares what there is to hear)
  m_sheetListener = m_app.getCurrentXsheet()->addListener(
      [this](TXsheetHandleCore::Event, int) { m_isToBeLookedAt = true; });
  m_sceneListener = m_app.getCurrentScene()->addListener(
      [this](const TSceneHandleCore::Notification &n) {
        m_isToBeLookedAt = true;
        if (n.event != TSceneHandleCore::Event::SceneSwitched) return;
        // nothing is kept of the one before
        m_wanted = m_mixed = SoundMix();
        m_track            = TSoundTrackP();
        m_played           = TSoundTrackP();
        if (m_work) m_work->isCancelled = true;
      });
}

ShellSound::~ShellSound() {
  if (m_output) m_output->stop();
  m_app.getCurrentScene()->removeListener(m_sceneListener);
  m_app.getCurrentXsheet()->removeListener(m_sheetListener);
}

void ShellSound::setOn(bool isOn) { m_isOn = isOn; }

void ShellSound::look() {
  if (!m_isToBeLookedAt) return;
  m_isToBeLookedAt  = false;
  ToonzScene *scene = m_app.getCurrentScene()->getScene();
  TXsheet *sheet    = m_app.getCurrentXsheet()->getXsheet();
  m_wanted = scene && sheet ? SoundMix::ofViewer(*sheet, m_playback.rate())
                            : SoundMix();
}

// What is wanted is mixed; or it is seen to that it will be
bool ShellSound::takeMixed() {
  if (m_work && m_work->isDone) {
    if (!m_work->isCancelled) {
      m_mixed = m_work->mix;
      m_track = m_work->track;
    }
    m_work.reset();
  }
  if (m_wanted == m_mixed) return true;
  if (m_work && m_work->mix != m_wanted) m_work->isCancelled = true;
  if (!m_work) m_work.reset(new Work(m_wanted));
  return false;
}

void ShellSound::finish() {
  look();
  while (!takeMixed()) std::this_thread::yield();
}

// Where the playback is, in frames of the range from its first on
double ShellSound::place() const {
  const ShellPlayback::Range range = m_playback.played();
  const double count               = range.to - range.from + 1;
  double at = m_app.getCurrentFrame()->getFrameIndex() - range.from +
              (m_time - m_playback.since()) * m_rate;
  if (m_playback.how() == ShellPlayback::How::Loop)
    return at - count * std::floor(at / count);
  return std::max(0., std::min(count, at));
}

bool ShellSound::isAsBefore() const {
  const ShellPlayback::Range range = m_playback.played();
  return range.from == m_range.from && range.to == m_range.to &&
         m_playback.how() == m_how &&
         m_track.getPointer() == m_played.getPointer();
}

// Whether the picture is where the sound is. (Not if somebody goes to another
// frame while it plays.)
bool ShellSound::isInStep() const {
  const double count = m_range.to - m_range.from + 1;
  double at          = m_at + m_heard * m_rate;
  if (m_how == ShellPlayback::How::Once) {
    // (the last frame is waited for, with all of its sound over)
    if (at >= count - 1 && place() >= count - 1) return true;
    return std::fabs(std::min(at, count) - place()) < 0.5;
  }
  double apart = std::fabs(at - count * std::floor(at / count) - place());
  apart        = std::min(apart, count - apart);
  return apart < 0.5;
}

void ShellSound::goSilent(double now) {
  if (m_state == State::Sounding) m_output->stop();
  m_playback.setLate(ShellPlayback::Late::Forgiven);
  m_state       = State::Silent;
  m_isAwaited   = false;
  m_from        = m_time;
  m_silentSince = now;
}

// Of what is played, and from where the picture is
ShellSoundTake ShellSound::take() const {
  const double perFrame = m_track->getSampleRate() / m_rate;
  ShellSoundTake take;
  take.track = m_track;
  take.from  = TINT32(std::lround(m_range.from * perFrame));
  take.to    = TINT32(std::lround((m_range.to + 1) * perFrame));
  take.at =
      std::min(take.to, TINT32(std::lround((m_range.from + m_at) * perFrame)));
  take.isLooping = m_how == ShellPlayback::How::Loop;
  return take;
}

// Another sound or other ends, without a gap: if the place that is heard
// remains the same, and is not so near to an end that the device may be past
// it already
bool ShellSound::goOnWithAnother() {
  if (m_track->getSampleRate() != m_played->getSampleRate()) return false;
  const double near = 0.5 * m_rate;
  double was        = m_at + m_heard * m_rate;
  double count      = m_range.to - m_range.from + 1;
  if (m_how == ShellPlayback::How::Loop) was -= count * std::floor(was / count);
  if (was > count - near) return false;
  was += m_range.from;
  const ShellPlayback::Range range = m_playback.played();
  const double is                  = place() + range.from;
  if (std::fabs(was - is) >= 0.5 || is > range.to + 1 - near) return false;
  m_range  = range;
  m_how    = m_playback.how();
  m_at     = place() - m_heard * m_rate;
  m_played = m_track;
  m_output->change(take());
  return true;
}

void ShellSound::sound(double now) {
  m_range  = m_playback.played();
  m_how    = m_playback.how();
  m_rate   = m_playback.rate();
  m_at     = place();
  m_played = m_track;
  m_output->play(take());
  m_playback.setLate(ShellPlayback::Late::MadeUp);
  m_state     = State::Sounding;
  m_from      = m_time;
  m_heard     = 0;
  m_heardAt   = now;
  m_isAwaited = true;
}

double ShellSound::time(double now) {
  if (!m_playback.isPlaying()) {
    if (m_state != State::Off) {
      if (m_state == State::Sounding) m_output->stop();
      m_state     = State::Off;
      m_isAwaited = false;
    }
    return m_time = now;
  }
  if (m_state == State::Off) {  // it has just begun
    // (told the time of the last call, which may be a moment ago)
    m_time        = m_playback.since();
    m_rate        = m_playback.rate();
    m_standstills = 0;
    goSilent(now);
    look();
    if (m_output && m_isOn && !m_wanted.isEmpty() &&
        m_app.getCurrentFrame()->isEditingScene() && !takeMixed()) {
      m_state      = State::Mixing;
      m_waitsSince = now;
    }
  }

  look();
  const bool isWanted = m_output && m_isOn && !m_wanted.isEmpty() &&
                        m_app.getCurrentFrame()->isEditingScene() &&
                        m_standstills < 2;
  const bool isMixed  = isWanted && takeMixed();

  switch (m_state) {
  case State::Off:
    break;
  case State::Mixing:
    if (!isWanted || (isMixed && !m_track) || now - m_waitsSince > longestMix)
      goSilent(now);
    else if (isMixed)
      sound(now);
    break;
  case State::Silent:
    m_time = m_from + now - m_silentSince;
    m_rate = m_playback.rate();
    // (as soon as there is something to hear)
    if (isMixed && m_track) sound(now);
    break;
  case State::Sounding: {
    // (mixed for another frame rate: it is elsewhere)
    if (!isWanted || !m_track || m_mixed.frameRate != m_playback.rate()) {
      goSilent(now);
      break;
    }
    const double heard = m_output->heard(now);
    if (heard > m_heard) {
      m_heard     = heard;
      m_heardAt   = now;
      m_isAwaited = false;
      m_time      = m_from + heard;
    } else if (now - m_heardAt >
               (m_isAwaited ? longestBeginning : longestStandstill)) {
      // the device is gone: once more, on the one there may be now
      if (++m_standstills < 2)
        sound(now);
      else
        goSilent(now);
      break;
    }
    if (m_isAwaited) break;
    if (isAsBefore() ? !isInStep() : !goOnWithAnother()) sound(now);
    break;
  }
  }
  return m_time;
}
