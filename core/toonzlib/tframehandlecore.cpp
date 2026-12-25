

#include "toonz/tframehandlecore.h"
#include "toonz/toonzscene.h"
#include "toonz/txshsimplelevel.h"
#include "toonz/txsheet.h"
#include "toonz/txshcell.h"
#include "toonz/sceneproperties.h"
#include "toutputproperties.h"

#include <cassert>
#include <chrono>

#include "toonz/txshsoundcolumn.h"

//=============================================================================

namespace {

#if 0
/* int getCurrentSceneFrameCount()
  {
    return 100; //
  TApp::instance()->getCurrentScene()->getScene()->getFrameCount();
  }*/

/* void getCurrentScenePlayRange(int &r0, int &r1, int &step)
  {

    ToonzScene *scene = TApp::instance()->getCurrentScene()->getScene();
    scene->getProperties()->getPreviewProperties()->getRange(r0, r1, step);
    if(r0>r1)
    {
      r0 = 0;
      r1 = scene->getFrameCount()-1;
    }

  r0 = 0;
    r1 = getCurrentSceneFrameCount()-1;
  }*/
#endif

bool getCurrentLevelFids(std::vector<TFrameId> &fids) {
  /*
TXshSimpleLevel *sl = TApp::instance()->getCurrentLevel()->getSimpleLevel();
if(!sl) return false;
sl->getFids(fids);
*/
  fids.push_back(TFrameId(1));
  return !fids.empty();
}

TFrameId getLastLevelFid() { return TFrameId(1); }

}  // namespace

//=============================================================================
// TFrameHandle
//-----------------------------------------------------------------------------

TFrameHandleCore::TFrameHandleCore()
    : m_frame(-1)
    , m_fid()
    , m_clockRunning(false)
    , m_previewFrameRate(25)
    , m_frameType(SceneFrame)
    , m_looping(false)
    , m_isPlaying(false)
    , m_scrubRange(0, -1)
    , m_audioColumn(0)
    , m_xsheet(0)
    , m_fps(0)
    , m_frame0(-1)
    , m_frame1(-1) {}

//-----------------------------------------------------------------------------

TFrameHandleCore::~TFrameHandleCore() {}

//-----------------------------------------------------------------------------

int TFrameHandleCore::getFrame() const { return m_frame; }

//-----------------------------------------------------------------------------

void TFrameHandleCore::setCurrentFrame(int frame) {
  if (m_frameType == LevelFrame) {
    // std::vector<TFrameId> fids;
    // if(!getCurrentLevelFids(fids)) return;

    if (m_fids.size() <= 0) return;
    if (frame - 1 >= (int)m_fids.size())
      setFid(m_fids.back());
    else
      setFid(m_fids[frame - 1]);
  } else
    setFrame(frame - 1);
}

//-----------------------------------------------------------------------------

void TFrameHandleCore::setFrame(int frame) {
  if (m_frame == frame && m_frameType == SceneFrame) return;
  m_frame = frame;
  if (m_frameType != SceneFrame) {
    m_frameType = SceneFrame;
    if (!m_listeners.notify(Event::FrameTypeChanged)) return;
  }
  m_listeners.notify(Event::FrameSwitched);
}

//-----------------------------------------------------------------------------

TFrameId TFrameHandleCore::getFid() const { return m_fid; }

//-----------------------------------------------------------------------------

void TFrameHandleCore::setFid(const TFrameId &fid) {
  if (m_fid == fid && m_frameType == LevelFrame) return;
  m_fid = fid;
  if (m_frameType != LevelFrame) {
    m_frameType = LevelFrame;
    if (!m_listeners.notify(Event::FrameTypeChanged)) return;
  }
  m_listeners.notify(Event::FrameSwitched);
}

//-----------------------------------------------------------------------------

void TFrameHandleCore::nextFrame(TFrameId id) {
  if (m_frameType == LevelFrame) {
    // std::vector<TFrameId> fids;
    // if(!getCurrentLevelFids(fids)) return;
    if (m_fids.size() <= 0) return;
    std::vector<TFrameId>::iterator it;
    it = std::upper_bound(m_fids.begin(), m_fids.end(), m_fid);
    if (it == m_fids.end()) {
      // There is no frame of the level beyond m_fid. Do not go past the first
      // frame after the last one.
      // TXshSimpleLevel *sl =
      // TApp::instance()->getCurrentLevel()->getSimpleLevel();
      if (id != 0) {
        setFid(id);
      } else {
        TFrameId fid = m_fids.back();  // sl->index2fid(sl->getFrameCount());
        setFid(fid);
      }
    } else
      setFid(*it);
  } else {
    setFrame(m_frame + 1);
  }
}

//-----------------------------------------------------------------------------

void TFrameHandleCore::prevFrame() {
  if (m_frameType == LevelFrame) {
    // std::vector<TFrameId> fids;
    if (m_fids.size() <= 0) return;
    std::vector<TFrameId>::iterator it;
    it = std::lower_bound(m_fids.begin(), m_fids.end(), m_fid);
    // when going backward, do not go before the first frame of the level
    if (it != m_fids.end() && it != m_fids.begin()) {
      --it;
      setFid(*it);
    } else {
      // if it after the last one, go to the last frame
      if (!m_fids.empty() && m_fid > m_fids.back()) setFid(m_fids.back());
    }
  } else {
    if (m_frame > 0) setFrame(m_frame - 1);
  }
}

//-----------------------------------------------------------------------------

void TFrameHandleCore::firstFrame() {
  if (m_frameType == LevelFrame) {
    // std::vector<TFrameId> fids;
    if (m_fids.size() <= 0) return;
    setFid(m_fids.front());
  } else {
    /*int r0,r1,step;
getCurrentScenePlayRange(r0,r1,step);*/
    setFrame(m_frame0);
  }
}

//-----------------------------------------------------------------------------

void TFrameHandleCore::lastFrame() {
  if (m_frameType == LevelFrame) {
    // std::vector<TFrameId> fids;
    if (m_fids.size() <= 0) return;
    setFid(m_fids.back());
  } else {
    /*int r0,r1,step;
getCurrentScenePlayRange(r0,r1,step);*/
    if (m_frame1 > 0) setFrame(m_frame1);
  }
}

//-----------------------------------------------------------------------------

void TFrameHandleCore::setPlaying(bool isPlaying) {
  if (m_isPlaying == isPlaying) return;
  m_isPlaying = isPlaying;
  m_listeners.notify(Event::IsPlayingStatusChanged);
}

//-----------------------------------------------------------------------------


void TFrameHandleCore::setTimer(int frameRate) {
  m_previewFrameRate = frameRate;
  if (m_clockRunning) stopClock();
  int interval   = troundp(1000.0 / double(m_previewFrameRate));
  m_clockRunning = true;
  startClock(interval);
}

//-----------------------------------------------------------------------------

void TFrameHandleCore::tick() {
  assert(isScrubbing());

  const long long elapsedTime =
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now() - m_clockStart)
          .count();
  int frame     = m_scrubRange.first + elapsedTime * m_fps / 1000;
  int lastFrame = m_scrubRange.second;
  // Finish the last frame's audition before stopping the range.
  if (frame > lastFrame) {
    const auto alive = m_listeners.alive();
    if (m_frame != lastFrame) setFrame(lastFrame);
    if (!*alive) return;
    stopScrubbing();
  } else if (m_frame != frame) {
    setFrame(frame);
  }
}

//-----------------------------------------------------------------------------

int TFrameHandleCore::getMaxFrameIndex() const {
  if (m_frameType == LevelFrame) {
    // std::vector<TFrameId> fids;
    if (m_fids.size() <= 0)
      return -1;
    else
      return m_fids.size() - 1;
  } else
    // return getCurrentSceneFrameCount()-1;
    return m_sceneFrameSize - 1;
}

//-----------------------------------------------------------------------------

int TFrameHandleCore::getFrameIndex() const {
  if (m_frameType == LevelFrame) {
    // std::vector<TFrameId> fids;
    if (m_fids.size() > 0) {
      std::vector<TFrameId>::const_iterator it =
          std::find(m_fids.begin(), m_fids.end(), m_fid);
      if (it != m_fids.end())
        return std::distance(m_fids.begin(), it);
      else {
        if (m_fid > m_fids.back())
          return m_fids.size();
        else
          return -1;
      }
    } else
      return -1;
  } else
    return m_frame;
}

//-----------------------------------------------------------------------------


void TFrameHandleCore::setFrameIndex(int index) {
  if (m_frameType == LevelFrame) {
    // std::vector<TFrameId> fids;
    if (m_fids.size() > 0 && 0 <= index && index < (int)m_fids.size())
      setFid(m_fids[index]);
  } else
    setFrame(index);
}


void TFrameHandleCore::scrubColumn(int r0, int r1, TXshSoundColumn *audioColumn,
                               double framePerSecond) {
  const auto alive = m_listeners.alive();
  m_audioColumn    = audioColumn;
  if (!scrub(r0, r1, framePerSecond) && *alive) m_audioColumn = 0;
}

void TFrameHandleCore::scrubXsheet(int r0, int r1, TXsheet *xsheet,
                               double framePerSecond) {
  const auto alive = m_listeners.alive();
  m_xsheet         = xsheet;
  if (!scrub(r0, r1, framePerSecond) && *alive) m_xsheet = 0;
}

// false also when a listener destroyed this handle
bool TFrameHandleCore::scrub(int r0, int r1, double framePerSecond) {
  if (isPlaying() || isScrubbing()) return false;
  bool onlyOneFrame = (r0 == r1);
  const auto alive  = m_listeners.alive();

  if (!isScrubbing() || !onlyOneFrame)
    if (!m_listeners.notify(Event::ScrubStarted)) return false;
  if (!onlyOneFrame) {
    m_fps        = framePerSecond;
    m_scrubRange = std::make_pair(r0, r1);
  }
  setFrame(r0);
  if (!*alive) return false;

  if (m_audioColumn)
    m_audioColumn->scrub(r0, r1);
  else if (m_xsheet) {
    // A deliberate range audition is one stream, not competing frame requests.
    m_xsheet->scrub(r0, true, r1);
  }

  if (onlyOneFrame) return false;

  m_clockStart   = std::chrono::steady_clock::now();
  m_clockRunning = true;
  startClock(40);
  return true;
}

void TFrameHandleCore::stopScrubbing() {
  if (!isScrubbing()) return;
  if (m_clockRunning) stopClock();
  m_clockRunning = false;
  m_scrubRange = std::make_pair(0, -1);
  if (m_audioColumn) m_audioColumn = 0;
  if (m_xsheet) {
    m_xsheet->stopScrub();
    m_xsheet = 0;
  }
  m_fps = 0;
  m_listeners.notify(Event::ScrubStopped);
}
