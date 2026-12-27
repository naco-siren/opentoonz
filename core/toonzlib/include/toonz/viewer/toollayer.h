#pragma once

#ifndef TOOLLAYER_H
#define TOOLLAYER_H

// What a tool draws on the canvas, in tiles of its own that lie over those of
// the scene (section 8.4 of doc/nexttoonz_native_shell_tools.md): to move a
// handle nothing below is drawn again.

#include "toonz/viewer/viewertiles.h"

#include <cstdint>
#include <memory>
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

namespace ViewerPicture {

class DVAPI ToolLayer {
public:
  //! The numbers of its tiles are below zero: the store can be Tiles' too.
  explicit ToolLayer(TileStore &store);
  ~ToolLayer();
  ToolLayer(const ToolLayer &)            = delete;
  ToolLayer &operator=(const ToolLayer &) = delete;

  //! \p paint draws in pixels from the centre of the view, y up.
  void draw(const TDimension &size, const Kept::Paint &paint);

  //! The tiles that something is drawn in. On a pixel that is d (0 to 1) it
  //! makes black (1 - d) + white d: whatever a tool lays over what, usual
  //! colours or TCanvasBlend::Contrast, the result is linear in d.
  struct Place {
    int black, white;  //!< What the tool draws on black, and on white.
    TPoint corner;     //!< Of the view's pixels.
  };
  const std::vector<Place> &places() const;
  std::size_t bytes() const;

  void clear();

private:
  struct Imp;
  std::unique_ptr<Imp> m_imp;
};

}  // namespace ViewerPicture

#endif  // TOOLLAYER_H
