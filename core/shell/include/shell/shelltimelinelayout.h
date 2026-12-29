#pragma once

#ifndef SHELLTIMELINELAYOUT_H
#define SHELLTIMELINELAYOUT_H

// Where the cells of a ShellTimeline are in a view in which the time goes to
// the right and the first column is at the bottom, as a layer below the
// others: from the upper left corner of all of it, y down, in whatever unit
// the view has.

#include "shell/shelltimeline.h"

#include <algorithm>
#include <cmath>

struct ShellTimelineLayout {
  double frameWidth = 18, layerHeight = 22;
  int frames = 1, layers = 1;  //!< That there is room for.

  //! Room for the scene and \p moreFrames after it, and for at least so many
  //! layers; an empty one is always there, on top.
  void fit(const ShellTimeline &timeline, int leastLayers, int moreFrames) {
    frames = std::max(timeline.rowCount(), timeline.currentRow() + 1) +
             std::max(0, moreFrames);
    layers = std::max({leastLayers, timeline.columnCount() + 1,
                       timeline.currentColumn() + 1});
  }

  double width() const { return frames * frameWidth; }
  double height() const { return layers * layerHeight; }

  double x(int row) const { return row * frameWidth; }
  //! Its upper edge.
  double y(int column) const { return (layers - 1 - column) * layerHeight; }

  // Beside it as well: then it is none that there is, below 0 or too large

  int rowAt(double x) const { return int(std::floor(x / frameWidth)); }
  int columnAt(double y) const {
    return layers - 1 - int(std::floor(y / layerHeight));
  }
};

#endif
