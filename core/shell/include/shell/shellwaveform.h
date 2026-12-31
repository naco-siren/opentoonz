#pragma once

#ifndef SHELLWAVEFORM_H
#define SHELLWAVEFORM_H

// How loud a sound is where, for a timeline to draw at any zoom (section 12 of
// doc/nexttoonz_native_shell_tools.md): counted once for each sound, on
// another thread, whatever the zoom and the frame rate.

#include "tsound.h"

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <thread>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TNZSHELL_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class DVAPI ShellWaveform {
public:
  //! Of all channels; 1 is what the sound has loudest.
  struct Extremes {
    float min = 0, max = 0;
  };

  //! On any thread. Not whole once \p isCancelled.
  explicit ShellWaveform(const TSoundTrackP &track,
                         const std::atomic<bool> *isCancelled = nullptr);

  //! Between two times, in seconds from its beginning on; nothing beyond its
  //! ends.
  Extremes between(double from, double to) const;

private:
  TSoundTrackP m_track;
  double m_scale = 0;  // 1 / the loudest
  // Each of these is of finest << (2 * level) samples
  static constexpr int finest = 64;
  std::vector<std::vector<Extremes>> m_levels;

  Extremes read(TINT32 from, TINT32 to) const;
};

//! Those of the sounds that are looked at. Main thread.
class DVAPI ShellWaveforms {
public:
  //! \p ready, on the main thread: one more is there.
  explicit ShellWaveforms(std::function<void()> ready);
  ~ShellWaveforms();
  ShellWaveforms(const ShellWaveforms &)            = delete;
  ShellWaveforms &operator=(const ShellWaveforms &) = delete;

  //! Null: it is being counted.
  std::shared_ptr<const ShellWaveform> of(const TSoundTrackP &track);
  //! Forgets the sounds that nobody else has any more.
  void clean();
  //! For tests: until all are there.
  void finish();

private:
  struct Work;
  std::function<void()> m_ready;
  std::map<const TSoundTrack *,
           std::pair<TSoundTrackP, std::shared_ptr<const ShellWaveform>>>
      m_all;
  std::unique_ptr<Work> m_work;
  std::shared_ptr<int> m_lifetime = std::make_shared<int>(0);

  void goOn();
};

#endif
