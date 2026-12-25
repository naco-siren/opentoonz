#pragma once

// The application's Render command as it was before step 20.1c of
// doc/nexttoonz_core_noqt.md, without its windows: RenderCommand's
// rasterRender(), multimediaRender() and resetBgColor()
// (toonz/rendercommand.cpp), statement by statement. It is what the
// application's renders are compared with, so it is not to be "kept up to
// date" with the code it was copied from.

#include "tfilepath.h"

#include <map>
#include <string>
#include <vector>

class ToonzScene;

namespace application_render {

struct Options {
  TFilePath path;           // decoded; its folder exists
  bool writeFiles = true;   // false: what a writer would get, only
  bool precompute = true;   // Preferences' "Precompute", raster renders only
  int threads     = 0;      // 0: the output settings'
};

struct Pixels {
  std::string left, right;  // nt::pixelHash()'s of 8-bit frames
  int corner[4] = {-1, -1, -1, -1};  // r, g, b, m at the bottom left
};

struct Render {
  // the bar "Building Schematic...": its maximum and the values it got
  int schematicMaximum = -1;
  std::vector<int> schematic;
  int dialogTotal = 0;      // "Precomputing %1 Frames"; the bar's maximum
  // the frames reported, from 0, with the column in a multimedia render;
  // in the order they were
  std::vector<std::pair<int, int>> reported;
  int failed = 0;
  std::map<int, Pixels> pixels;  // not in a multimedia render
};

// The range, the step and everything else come from the scene's output
// settings. False when there is nothing to render.
bool render(ToonzScene *scene, const Options &options, Render &out);

// nt::pixelHash()'s name for an 8-bit picture file, read back.
std::string fileHash(const TFilePath &file, int corner[4] = nullptr);

}  // namespace application_render
