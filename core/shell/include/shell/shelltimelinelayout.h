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
#include <functional>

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

  // How wide a frame is, for more of them or more of each. A whole number, or
  // the lines between them would be blurred

  static double nearestWidth(double width) {
    return std::min(48., std::max(4., std::round(width)));
  }
  //! Where what is seen has to begin when they are \p width wide, so that what
  //! is \p at from there stays where it is. Now it begins at \p left.
  double leftAfter(double width, double left, double at) const {
    return (left + at) / frameWidth * width - at;
  }
  //! Of the frames that have a number: every so many.
  int numbersEvery() const {
    for (int step : {1, 5, 10, 20})
      if (step * frameWidth >= 40) return step;
    return 50;
  }

  int rowAt(double x) const { return int(std::floor(x / frameWidth)); }
  int columnAt(double y) const {
    return layers - 1 - int(std::floor(y / layerHeight));
  }

  // The ruler above the cells: on top the marks of the onion skin, in two
  // lines, those that stay on their frame and, below them, those that go with
  // the current one; and then the numbers.

  double markHeight = 18;  //!< Of both lines; 0 if there are none.
  //! Of the ends of the range that is played, along the upper edge of the
  //! numbers. Without a range there is nothing there to take hold of.
  double rangeHeight = 7;

  enum class OnRuler { Numbers, Range, Fixed, Moving };
  OnRuler onRulerAt(double y) const {
    return y >= markHeight + rangeHeight ? OnRuler::Numbers
           : y >= markHeight             ? OnRuler::Range
           : y < 0.5 * markHeight        ? OnRuler::Fixed
                                         : OnRuler::Moving;
  }

  // What the pointer takes hold of. Along the upper edge of the cells that are
  // not empty is the grip to move them by; beside what is selected is a tab, at
  // its end, to make that longer or shorter. The places are those of the Qt
  // application's horizontal timeline.

  double gripHeight = 6, tabWidth = 8, tabHeight = 14;

  struct Rect {
    double x = 0, y = 0, width = 0, height = 0;
    bool contains(double px, double py) const {
      return x <= px && px < x + width && y <= py && py < y + height;
    }
  };
  struct Hold {
    ShellTimeline::Grip grip = ShellTimeline::Grip::Cell;
    int row = 0, column = 0;
  };
  //! As ShellTimeline::layer(), which takes long to ask of many cells.
  typedef std::function<ShellTimelineLayer(int column)> LayerOf;

  //! Whether what is selected can be made longer, and with the command key
  //! down also upwards.
  static bool hasEnd(const ShellTimeline &timeline, const LayerOf &layerOf) {
    const ShellCells s = timeline.selection();
    for (int c = s.c0; c <= std::min(s.c1, timeline.columnCount() - 1); ++c)
      if (layerOf(c).isForeign()) return false;
    return !s.isEmpty();
  }
  static bool hasStart(const ShellTimeline &timeline, const LayerOf &layerOf) {
    const ShellCells s = timeline.selection();
    if (s.r0 <= 0 || !hasEnd(timeline, layerOf)) return false;
    for (int c = s.c0; c <= s.c1; ++c)
      if (!timeline.spans(c, s.r0, s.r1).empty()) return true;
    return false;
  }
  Rect end(const ShellCells &s) const {
    return {x(s.r1 + 1), y(s.c0) + layerHeight - tabHeight - 2, tabWidth,
            tabHeight};
  }
  Rect start(const ShellCells &s) const {
    return {x(s.r0) - tabWidth, y(s.c0) + layerHeight - tabHeight - 2, tabWidth,
            tabHeight};
  }

  Hold holdAt(const ShellTimeline &timeline, const LayerOf &layerOf, double px,
              double py, bool isCommandDown) const {
    typedef ShellTimeline::Grip Grip;
    Hold hold;
    hold.row           = std::max(0, rowAt(px));
    hold.column        = std::min(std::max(0, columnAt(py)), layers - 1);
    const ShellCells s = timeline.selection();
    if (!s.isEmpty() && end(s).contains(px, py) && hasEnd(timeline, layerOf))
      hold.grip = Grip::End;
    else if (isCommandDown && !s.isEmpty() && start(s).contains(px, py) &&
             hasStart(timeline, layerOf))
      hold.grip = Grip::Start;
    else if (py - y(hold.column) < gripHeight &&
             hold.column < timeline.columnCount() &&
             !timeline.spans(hold.column, hold.row, hold.row).empty() &&
             !layerOf(hold.column).isForeign())
      hold.grip = Grip::Block;
    return hold;
  }
};

#endif
