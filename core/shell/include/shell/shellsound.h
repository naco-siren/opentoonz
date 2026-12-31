#pragma once

#ifndef SHELLSOUND_H
#define SHELLSOUND_H

// The scene's sound while it plays (section 12 of
// doc/nexttoonz_native_shell_tools.md). The picture goes by what is heard: a
// frame there is no time for is left out, the sound goes on.
//
//   ShellSound        which sound, from where, and what time it is by it
//   ShellSoundOutput  the system's sound output
//   ShellSoundVoice   the part of one that runs on the system's audio thread

#include "shell/shellapplication.h"
#include "shell/shellplayback.h"

#include "toonz/soundmix.h"

#include <atomic>
#include <functional>
#include <memory>
#include <thread>

#undef DVAPI
#undef DVVAR
#ifdef TNZSHELL_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//! What is to be heard. The track has whole numbers of 16 bits.
struct ShellSoundTake {
  TSoundTrackP track;
  // Samples: silence is where the track has none
  TINT32 from = 0, to = 0;  //!< This one no longer.
  TINT32 at      = 0;       //!< The first one, between the two.
  bool isLooping = false;
};

//! All of it on the main thread, and none of it waits for the device.
class DVAPI ShellSoundOutput {
public:
  virtual ~ShellSoundOutput() {}
  //! In place of what sounds. At the end it goes on with silence.
  virtual void play(const ShellSoundTake &take) = 0;
  //! That in place of what sounds, which goes on where it is, whatever
  //! \p take has as its first sample: another track, with as many samples in
  //! a second, or other ends.
  virtual void change(const ShellSoundTake &take) = 0;
  virtual void stop()                             = 0;
  //! For how many seconds the last play() has been heard at \p now, silence
  //! at the end included. 0: not yet, or not any more, or there is no device.
  //! It stands still when the device does.
  virtual double heard(double now) const = 0;
};

//! Makes the samples for the device. render() is of the device's thread: it
//! does not wait for anybody, allocates nothing and frees nothing. All else is
//! of one other thread.
class DVAPI ShellSoundVoice {
public:
  ShellSoundVoice();
  ~ShellSoundVoice();  //!< When render() is not called any more.
  ShellSoundVoice(const ShellSoundVoice &)            = delete;
  ShellSoundVoice &operator=(const ShellSoundVoice &) = delete;

  void play(const ShellSoundTake &take);
  void change(const ShellSoundTake &take);
  void stop();
  double heard(double now) const;

  //! \p when, in seconds of the clock that heard() is asked by: the first of
  //! these samples leaves the loudspeaker. False: there is only silence.
  bool render(float *const *channels, int channelCount, int count, double when);

private:
  struct Order;
  Order *m_playing = nullptr;  // the device's thread's
  TINT32 m_at      = 0;
  double m_played  = 0;  // samples of the last play()
  std::atomic<Order *> m_next{nullptr}, m_done{nullptr};
  unsigned m_number = 0;  // of the last play() or stop()

  // What render() did last, for heard(): changed only while m_edits is odd
  std::atomic<unsigned> m_edits{0};
  std::atomic<unsigned> m_renderedNumber{0};
  std::atomic<double> m_renderedFrom{0}, m_renderedTo{0}, m_renderedWhen{0};

  void put(Order *order);
  void drop(Order *orders);
};

//! The system's (AVAudioEngine). \p volume: 0 for a machine that is not to be
//! heard. Elsewhere than on macOS and iPadOS there is none: nullptr.
DVAPI std::unique_ptr<ShellSoundOutput> newSystemSoundOutput(double volume = 1);

//! The same without a device, for tests: \p pull gets the next samples of two
//! channels, on any one thread, and is false when nothing is on.
typedef std::function<bool(float *left, float *right, int count)>
    ShellSoundPull;
DVAPI std::unique_ptr<ShellSoundOutput> newPulledSoundOutput(
    ShellSoundPull &pull);

//------------------------------------------------------------------------------

//! Main thread. Whoever has the clock of a ShellPlayback asks it what time it
//! is: time() instead of the system's.
class DVAPI ShellSound {
public:
  //! Without an output nothing sounds, and time() is the system's.
  ShellSound(ShellApplication &app, ShellPlayback &playback,
             std::unique_ptr<ShellSoundOutput> output);
  ~ShellSound();
  ShellSound(const ShellSound &)            = delete;
  ShellSound &operator=(const ShellSound &) = delete;

  //! Off: the scene plays without. Also while it plays.
  bool isOn() const { return m_isOn; }
  void setOn(bool isOn);

  //! The time ShellPlayback is to be told, seconds as \p now is, the
  //! system's. While the scene plays with sound it is the sound's: it stands
  //! still until that is heard. Has the sound begin, end and follow.
  double time(double now);

  //! It plays, and time() stands still: to be asked again soon.
  bool isWaiting() const { return m_state == State::Mixing || m_isAwaited; }
  bool isSounding() const { return m_state == State::Sounding; }

  //! For tests: until what is being mixed is.
  void finish();

private:
  enum class State {
    Off,       // the scene does not play
    Silent,    // it does, by the system's clock
    Mixing,    // it is to begin when the sound is there
    Sounding,  // by the sound's
  };

  ShellApplication &m_app;
  ShellPlayback &m_playback;
  std::unique_ptr<ShellSoundOutput> m_output;
  int m_sheetListener, m_sceneListener;

  bool m_isOn          = true;
  State m_state        = State::Off;
  double m_time        = 0;  // the last one told
  double m_silentSince = 0;  // by the system's clock, when m_time was m_from
  double m_from        = 0;
  double m_waitsSince  = 0;  // of the system's

  // Sounding
  double m_heard = 0, m_heardAt = 0;
  bool m_isAwaited  = false;  // nothing of it is heard yet
  int m_standstills = 0;
  ShellPlayback::Range m_range;
  ShellPlayback::How m_how = ShellPlayback::How::Once;
  double m_rate            = 0;
  double m_at              = 0;  // the place it began at: frames from the first
  TSoundTrackP m_played;

  // What the scene sounds like, and what is mixed of that
  bool m_isToBeLookedAt = true;
  SoundMix m_wanted, m_mixed;
  TSoundTrackP m_track;
  struct Work;
  std::unique_ptr<Work> m_work;

  void look();
  bool takeMixed();
  double place() const;
  void goSilent(double now);
  void sound(double now);
  bool isInStep() const;
  bool isAsBefore() const;
  ShellSoundTake take() const;
  bool goOnWithAnother();
};

#endif
