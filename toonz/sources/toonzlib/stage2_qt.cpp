// The checks of stage2.h following a menu action (step 17b of
// doc/nexttoonz_core_noqt.md): built with Qt only. The action is read and
// flipped through StageCheckToggle; it outlives the checks' use of it, as
// before (the main window makes it and keeps it).

#include "toonz/stage2.h"

#include <QAction>

namespace {
StageCheckToggle toggleOf(QAction *action) {
  StageCheckToggle t;
  if (!action) return t;
  t.isChecked  = [action]() { return action->isChecked(); };
  t.trigger    = [action]() { action->trigger(); };
  t.setChecked = [action](bool on) { action->setChecked(on); };
  return t;
}
}  // namespace

void CameraTestCheck::setToggle(QAction *toggle) {
  setToggle(toggleOf(toggle));
}

void CleanupPreviewCheck::setToggle(QAction *toggle) {
  setToggle(toggleOf(toggle));
}

void SetScanCropboxCheck::setToggle(QAction *toggle) {
  setToggle(toggleOf(toggle));
}
