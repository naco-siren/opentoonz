#pragma once

#ifndef STAGEPARTS_H
#define STAGEPARTS_H

// What a frame of the scene is made of when it is drawn on a raster, for
// drawing again only what has changed of it (section 8.5 of
// doc/nexttoonz_phase3_canvas.md). What uses it is ViewerPicture::Kept
// (toonz/viewer/viewerpicture.h).

#include "canvas/tcanvaspart.h"
#include "tgeometry.h"
#include "timage.h"
#include "traster.h"

#include <cstdint>
#include <map>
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

namespace Stage {

class Player;

//! One of the pictures a frame is put together from, as numbers that are the
//! same as long as it is drawn the same.
struct DVAPI FramePart {
  enum Kind { Drawn, Pixels } m_kind = Drawn;

  // Drawn: a vector image, a mesh, a deformed picture
  TCanvasTrace::Calls m_calls;

  // Pixels: a raster that is resampled
  std::uint64_t m_how = 0;  //!< Where it goes, its opacity, its palette, ...
  TAffine m_aff;            //!< From its pixels to those drawn on.
  TDimension m_size;
  std::vector<std::uint64_t> m_tiles;  //!< Its pixels, a square at a time.
  //! Whether put on a layer of its own first, and the layer then on what is
  //! below, it looks the same.
  bool m_canBeLayer = false;

  // Where it comes from
  const TImage *m_image  = nullptr;
  std::uint64_t m_player = 0;

  static const int c_tile = 64;
  void setPixels(const TRasterP &ras, const TRect &only);
  TRect whereTile(int index) const;  //!< In its own pixels.
  TCanvasIRect bounds(const TCanvasIRect &view) const;
  //! Where the pixels \p rect of the raster go.
  TCanvasIRect placed(const TRect &rect, const TCanvasIRect &view) const;
  //! Where a frame with \p other in its place can be different.
  TCanvasIRect difference(const FramePart &other,
                          const TCanvasIRect &view) const;
};

//! Everything a frame is put together from, the lowest first.
struct DVAPI FrameParts {
  std::vector<FramePart> m_parts;

  // Where to look: with m_before, only at m_image in \p m_where (pixels
  // drawn on; empty: everywhere), at the images that have m_palette, whose
  // pixels are as before, and at what is placed differently. The others are
  // taken over from there.
  const FrameParts *m_before = nullptr;
  const TImage *m_image      = nullptr;
  const TPalette *m_palette  = nullptr;
  TCanvasIRect m_where;

  //! The one of m_before that comes next, if it need not be looked at.
  bool takeOver(const Player &player, const TImage *image);
  const FramePart *before(const Player &player, const TImage *image) const;
  //! Whether m_where is of it: the current column's in this frame. The same
  //! image may be elsewhere too, in another column, in a sub-xsheet or as an
  //! onion skin, and there it is changed somewhere else.
  static bool isWorkedOn(const Player &player);
  static std::uint64_t key(const Player &player);
};

//! How to draw some of the parts, or some of the pixels.
struct DVAPI FrameRange {
  int m_from = 0, m_to = -1;  //!< Which parts; -1: to the last.
  TRect m_only;               //!< Which pixels. The others may change too.

  //! What rasters are put together on before they go on the target: one
  //! after the other, as long as nothing else comes between them.
  TRaster32P m_group;
  //! Whether something is on it: before, from the parts below m_from, and
  //! after, if RasterPainter::flushRasterImages() is not called.
  bool m_isGroupOpen = false;

  //! Parts that are there already, by their number.
  const std::map<int, TRaster32P> *m_layers = nullptr;
};

}  // namespace Stage

#endif  // STAGEPARTS_H
