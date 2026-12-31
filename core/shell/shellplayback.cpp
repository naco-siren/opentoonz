#include "shell/shellplayback.h"

#include "toonz/preferences.h"
#include "toonz/sceneproperties.h"
#include "toonz/toonzscene.h"
#include "toutputproperties.h"

#include <algorithm>
#include <cmath>

ShellPlayback::ShellPlayback(ShellApplication &app,
                             std::function<void()> changed)
    : m_app(app), m_changed(std::move(changed)) {
  m_sceneListener = m_app.getCurrentScene()->addListener(
      [this](const TSceneHandleCore::Notification &n) {
        if (n.event == TSceneHandleCore::Event::SceneSwitched) {
          // what was pressed was of the other one
          if (m_isPressed) m_app.setCellsDragged(false);
          m_isPressed = false;
          stop();
          sceneChanged();
        } else if (n.event == TSceneHandleCore::Event::SceneChanged)
          sceneChanged();
      });
  m_frameListener =
      m_app.getCurrentFrame()->addListener([this](TFrameHandleCore::Event e) {
        if (e == TFrameHandleCore::Event::IsPlayingStatusChanged && m_changed)
          m_changed();
      });
  m_told = range();
}

ShellPlayback::~ShellPlayback() {
  release();
  stop();
  m_app.getCurrentFrame()->removeListener(m_frameListener);
  m_app.getCurrentScene()->removeListener(m_sceneListener);
}

//-----------------------------------------------------------------------------

bool ShellPlayback::isPlaying() const {
  return m_app.getCurrentFrame()->isPlaying();
}

double ShellPlayback::rate() const {
  ToonzScene *scene = m_app.getCurrentScene()->getScene();
  return scene ? std::max(1.0, scene->getProperties()
                                   ->getOutputProperties()
                                   ->getFrameRate())
               : 1;
}

ShellPlayback::Range ShellPlayback::played() const {
  const TFrameHandleCore *frames = m_app.getCurrentFrame();
  const Range set                = range();
  if (frames->isEditingScene() && !set.isEmpty()) return set;
  Range all;
  all.to = std::max(0, frames->getMaxFrameIndex());
  return all;
}

void ShellPlayback::show(int frame) {
  m_app.getCurrentFrame()->setCurrentFrame(frame + 1);
}

// FlipConsole::doButtonPressed()
void ShellPlayback::play(How how, double now) {
  if (isPlaying()) return stop();
  if (!m_app.getCurrentScene()->getScene()) return;
  m_how             = how;
  m_since           = now;
  const Range range = played();
  const int frame   = m_app.getCurrentFrame()->getFrameIndex();
  m_app.getCurrentFrame()->setPlaying(true);
  show(frame <= range.from || frame >= range.to ? range.from : frame);
}

void ShellPlayback::stop() { m_app.getCurrentFrame()->setPlaying(false); }

double ShellPlayback::due() const { return m_since + 1 / rate(); }

// FlipConsole::playNextFrame(), which leaves none out
void ShellPlayback::tick(double now) {
  if (!isPlaying()) return;
  const double every = 1 / rate(), late = now - m_since;
  int steps = int(std::floor(late / every + 1e-6));
  if (steps <= 0) return;
  m_since += steps * every;
  if (late > 1 + every && m_late == Late::Forgiven) {  // on from here
    steps   = 1;
    m_since = now;
  }

  const Range range = played();
  int frame         = m_app.getCurrentFrame()->getFrameIndex();
  for (int i = 0; i < steps; ++i) {
    if (m_how == How::Once && frame == range.to) {
      if (i > 0) {  // nobody has seen it yet
        m_since = now;
        break;
      }
      stop();
      if (Preferences::instance()->rewindAfterPlaybackEnabled())
        show(range.from);
      return;
    }
    frame = frame + 1 > range.to ? range.from : frame + 1;
  }
  show(frame);
}

//-----------------------------------------------------------------------------
// The range

ShellPlayback::Range ShellPlayback::range() const {
  if (!m_app.getCurrentScene()->getScene()) return Range();
  const TSheetCmd::PlayRange set =
      TSheetCmd::getPlayRange(m_app.getXsheetCmdContext());
  Range range;
  if (set.r0 <= set.r1) range.from = set.r0, range.to = set.r1;
  return range;
}

void ShellPlayback::sceneChanged() {
  const Range now = range();
  if (now.from == m_told.from && now.to == m_told.to) return;
  m_told = now;
  if (m_changed) m_changed();
}

// RowArea::setMarker()
void ShellPlayback::setEnd(int row, bool isFrom) {
  release();
  const TXsheetCmdContext &context = m_app.getXsheetCmdContext();
  TSheetCmd::PlayRange range       = TSheetCmd::getPlayRange(context);
  if (range.r0 > range.r1) {
    range.r0 = 0;
    range.r1 = context.scene->getScene()->getFrameCount() - 1;
    if (range.r1 < 0) range.r1 = 1;
  }
  row = std::max(0, row);
  if (isFrom) {
    range.r0 = row;
    range.r1 = std::max(range.r1, row);
  } else {
    range.r1 = row;
    range.r0 = std::min(range.r0, row);
    if (range.step > 1) range.r1 -= (range.r1 - range.r0) % range.step;
  }
  TSheetCmd::setPlayRange(range, context);
}

void ShellPlayback::setFrom(int row) { setEnd(row, true); }

void ShellPlayback::setTo(int row) { setEnd(row, false); }

void ShellPlayback::clearRange() {
  release();
  if (range().isEmpty()) return;
  const TXsheetCmdContext &context = m_app.getXsheetCmdContext();
  TSheetCmd::PlayRange none        = TSheetCmd::getPlayRange(context);
  none.r0 = 0, none.r1 = -1;
  TSheetCmd::setPlayRange(none, context);
}

// RowArea::mousePressEvent() and PlayRangeModifier
bool ShellPlayback::press(int row) {
  release();
  const TXsheetCmdContext &context = m_app.getXsheetCmdContext();
  if (!context.scene->getScene()) return false;
  TSheetCmd::PlayRange range = TSheetCmd::getPlayRange(context);
  const bool isSet           = range.r0 <= range.r1;
  if (!isSet) {
    range.r0 = 0;
    range.r1 = context.scene->getScene()->getFrameCount() - 1;
    if (range.r1 < 0) return false;
  }
  if (row != range.r0 && row != range.r1) return false;
  if (!isSet) TSheetCmd::setPlayRange(range, context);
  m_before        = range;
  m_isFromPressed = row == range.r0;
  m_isPressed     = true;
  m_app.setCellsDragged(true);
  return true;
}

void ShellPlayback::drag(int row) {
  if (!m_isPressed) return;
  row                              = std::max(0, row);
  const TXsheetCmdContext &context = m_app.getXsheetCmdContext();
  TSheetCmd::PlayRange range       = TSheetCmd::getPlayRange(context);
  int &pressed                     = m_isFromPressed ? range.r0 : range.r1;
  if (row == pressed) return;
  pressed = row;
  if (range.r0 > range.r1) {  // past the other end, which it is from then on
    std::swap(range.r0, range.r1);
    m_isFromPressed = !m_isFromPressed;
  }
  TSheetCmd::setPlayRangeWithoutUndo(range, context);
}

void ShellPlayback::release() {
  if (!m_isPressed) return;
  m_isPressed = false;
  m_app.setCellsDragged(false);
  const TXsheetCmdContext &context = m_app.getXsheetCmdContext();
  const TSheetCmd::PlayRange now   = TSheetCmd::getPlayRange(context);
  if (now.r0 != m_before.r0 || now.r1 != m_before.r1)
    TSheetCmd::addPlayRangeUndo(m_before, context);
}
