// What both drivers write down of the current palette after a step that is
// about it (style, newstyle, newpage, namestyle, namepage, color, wheel).
#pragma once

#include "tcolorstyles.h"
#include "tconvert.h"
#include "toonz/tpalettehandlecore.h"
#include "tpalette.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

inline std::string paletteState(const TPaletteHandleCore &handle) {
  TPalette *p = handle.getPalette();
  if (!p) return "none";
  // (the Qt application gives a new palette its frame, -1 until then, with the
  // next one that is gone to)
  std::string s = "current " + std::to_string(handle.getStyleIndex()) +
                  " frame " + std::to_string(std::max(0, p->getFrame()));
  for (int i = 0; i < p->getPageCount(); ++i) {
    TPalette::Page *page = p->getPage(i);
    s += " | " + ::to_string(page->getName()) + ":";
    for (int k = 0; k < page->getStyleCount(); ++k) {
      const TColorStyle *style = page->getStyle(k);
      const TPixel32 c         = style->getMainColor();
      char color[40];
      std::snprintf(color, sizeof color, "%d,%d,%d,%d", c.r, c.g, c.b, c.m);
      s += " " + std::to_string(page->getStyleId(k)) + "=" +
           ::to_string(style->getName()) + "(" +
           std::to_string(style->getTagId()) + " " + color + ")";
    }
  }
  return s;
}

// "1,2,3 4,5,6": the numbers of the next one
inline bool nextNumbers(const char *&at, int *numbers, int count) {
  while (*at == ' ') ++at;
  if (!*at) return false;
  for (int i = 0; i < count; ++i) {
    numbers[i] = std::atoi(at);
    while (*at && *at != ',' && *at != ' ') ++at;
    if (*at == ',') ++at;
  }
  return true;
}
