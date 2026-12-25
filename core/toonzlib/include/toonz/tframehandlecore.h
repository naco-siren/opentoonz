#pragma once

#ifndef TFRAMEHANDLECORE_H
#define TFRAMEHANDLECORE_H

#include "tcommon.h"
#include "tfilepath.h"
#include "tlistenerlist.h"

#include <chrono>
#include <functional>
#include <utility>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

// The current frame without Qt (step 16c of doc/nexttoonz_core_noqt.md, decision
// Q16-A (b)): the state and what changes it; what was a Qt signal is an
// event for the listeners (tlistenerlist.h: called at once, after the state
// changed, in the order they were added). The interface uses the Qt class
// of the old name, TFrameHandle (toonz/tframehandle.h, toonzqt), which is one of these
// and emits the signals as before.
//
// Scrubbing runs on a clock the interface's class provides (startClock,
// stopClock, tick); without one it stops at the first frame.
class TXshSoundColumn;
class TXsheet;

class DVAPI TFrameHandleCore {
public:
  enum FrameType { SceneFrame, LevelFrame };

  enum class Event {
    FrameSwitched,
    ScrubStarted,
    ScrubStopped,
    FrameTypeChanged,
    IsPlayingStatusChanged
  };
  typedef std::function<void(Event event)> Listener;

  TFrameHandleCore();
  virtual ~TFrameHandleCore();

  int addListener(Listener listener) {
    return m_listeners.add(std::move(listener));
  }
  void removeListener(int id) { m_listeners.remove(id); }

  // the frame number (1, 2, ...) of the scene or of the level being edited
  void setCurrentFrame(int index);

  int getFrame() const;
  void setFrame(int frame);  // => m_frameType = SceneFrame

  TFrameId getFid() const;
  void setFid(const TFrameId &id);  // => m_frameType = LevelFrame

  bool isPlaying() const { return m_isPlaying; }
  bool isScrubbing() const { return m_scrubRange.first <= m_scrubRange.second; }
  FrameType getFrameType() const { return m_frameType; }

  void scrubColumn(int r0, int r1, TXshSoundColumn *audioColumn,
                   double framePerSecond = 25);
  void scrubXsheet(int r0, int r1, TXsheet *xsh, double framePerSecond = 25);
  void stopScrubbing();

  bool isEditingLevel() const { return getFrameType() == LevelFrame; }
  bool isEditingScene() const { return getFrameType() == SceneFrame; }

  int getMaxFrameIndex() const;
  int getFrameIndex() const;
  void setFrameIndex(int index);

  void setSceneFrameSize(int frameSize) { m_sceneFrameSize = frameSize; }
  void setFrameRange(int f0, int f1) {
    m_frame0 = f0;
    m_frame1 = f1;
  }
  void setFrameIds(const std::vector<TFrameId> &fids) { m_fids = fids; }
  int getStartFrame() { return m_frame0; }
  int getEndFrame() { return m_frame1; }

  void nextFrame(TFrameId = 0);
  void prevFrame();
  void firstFrame();
  void lastFrame();
  void setPlaying(bool isPlaying);

  //! What the clock calls, every interval startClock was given.
  void tick();

protected:
  //! Starts calling tick() every intervalMs milliseconds (on the thread of
  //! this handle), until stopClock(). Here, nothing: the interface's class
  //! has the clock.
  virtual void startClock(int intervalMs) {}
  virtual void stopClock() {}

private:
  int m_frame;     // valid if m_frameType == SceneFrame
  TFrameId m_fid;  // valid if m_frameType == LevelFrame
  int m_sceneFrameSize, m_frame0, m_frame1;
  std::vector<TFrameId> m_fids;
  bool m_clockRunning;
  int m_previewFrameRate;
  FrameType m_frameType;
  bool m_looping, m_isPlaying;
  TXshSoundColumn *m_audioColumn;
  TXsheet *m_xsheet;
  std::pair<int, int> m_scrubRange;
  double m_fps;
  std::chrono::steady_clock::time_point m_clockStart;
  TListenerList<Event> m_listeners;

  void setTimer(int frameRate);
  bool scrub(int r0, int r1, double framePerSecond);
};

#endif
