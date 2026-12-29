#pragma once

#include <CoreGraphics/CoreGraphics.h>

#include "shell/shellonionskin.h"
#include "shell/shellplayback.h"
#include "shell/shelltimelinelayout.h"

// The cells of the timeline and the ruler above them as pictures: Core
// Graphics and Core Text alone, so that a view of UIKit can show them too.
// Contexts with y down, one unit to a point.

struct NTTimelineLook {
  bool isDark       = false;
  CGFloat accent[3] = {0, 0.48, 1};  // the system's, sRGB
  bool isCommandDown = false;         // then it can be made longer at its start too
};

const CGFloat kNTRulerHeight = 20;  // of the numbers alone

// What the ruler has above its numbers
struct NTOnionLook {
  std::vector<ShellOnionMark> marks;
  bool isOn           = false;
  int pointed         = -1;  // the frame that a click would do something to
  bool isPointedFixed = false;
};

// What of the cells is in \p dirty. \p layerOf says what timeline.layer() does,
// which takes long to ask of a column with many cells.
void ntDrawTimelineCells(CGContextRef context, CGRect dirty, const ShellTimeline &timeline,
                         const ShellTimelineLayout &layout, const NTTimelineLook &look,
                         const ShellTimelineLayout::LayerOf &layerOf);

// The ruler over the cells from \p left on, in \p bounds.
void ntDrawTimelineRuler(CGContextRef context, CGRect bounds, CGFloat left,
                         const ShellTimeline &timeline, const ShellTimelineLayout &layout,
                         const NTTimelineLook &look, const NTOnionLook &onion,
                         const ShellPlayback::Range &range);
