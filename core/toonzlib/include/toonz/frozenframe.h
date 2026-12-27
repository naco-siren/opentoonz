#pragma once

#ifndef FROZENFRAME_H
#define FROZENFRAME_H

// A frame of the scene as it is at one moment, to be drawn by other threads
// while the scene goes on changing (section 8.2 of
// doc/nexttoonz_native_shell_tools.md). What uses it is ViewerPicture::Tiles
// (toonz/viewer/viewertiles.h).

#include "canvas/tcanvassplitter.h"
#include "tgeometry.h"
#include "timage.h"
#include "tpalette.h"
#include "traster.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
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

struct FrameParts;

//! A raster of the frame and how it is put there.
struct FrozenRaster {
  TRasterP m_raster;
  TPaletteP m_palette;
  // RasterPainter::Node's
  TAffine m_placed;
  TPointD m_shift;
  TPixel32 m_color     = TPixel32::Black;
  bool m_inksOnly      = false;
  bool m_doPremultiply = false;
  bool m_whiteTransp   = false;
  bool m_isFirstColumn = false;
  bool m_isDarkened    = false;
};

//! Copies of the scene's rasters and palettes, for one snapshot after the
//! other: of a raster that has not changed there is one, and where one has
//! changed only that part is copied.
/*!
  To be used, and the snapshots to be let go of, by one thread. The others
  only read what a snapshot has.
*/
class DVAPI RasterCopies {
public:
  //! What all copies may take, those that only old snapshots have included.
  void setLimit(std::size_t bytes) { m_limit = bytes; }
  std::size_t bytes() const { return *m_bytes; }

  //! Between the two, get() is called for all there is in a snapshot: what
  //! it was not called for is let go of.
  void begin();
  void end();

  //! The pixels of \p raster, of which \p tiles are the numbers (see
  //! FramePart). Null: there is no room for them.
  std::shared_ptr<const TRasterP> get(const TImage *image,
                                      const TRasterP &raster,
                                      const std::vector<std::uint64_t> &tiles);
  //! \p palette as it is in its current frame, solid colours only.
  TPaletteP get(TPalette *palette);

  //! The picture a deformed column is drawn with (StageMesh::drawDeformed()),
  //! one for each \p slot: \p paint makes it when there is none of this size
  //! and \p content (see TCanvasImage::content; 0: always). Null: there is no
  //! room for it. Outside of begin() and end() too.
  std::shared_ptr<const TRasterP> getTexture(
      std::uint64_t slot, std::uint64_t content, const TDimension &size,
      const std::function<void(const TRaster32P &)> &paint);

  //! Room for something else that is counted with them; null if there is none.
  //! (It is not let go of for a copy.)
  std::shared_ptr<TRasterP> room(const TDimension &size) {
    return make(TRaster32P(1, 1), size);
  }
  std::size_t limit() const { return m_limit; }

  void clear();

private:
  struct Copy {
    std::shared_ptr<TRasterP> raster;
    std::vector<std::uint64_t> tiles;
    bool isUsed = false;
  };
  struct Texture {
    std::shared_ptr<TRasterP> raster;
    std::uint64_t content = 0;
    bool isUsed           = false;
  };
  std::map<const TImage *, Copy> m_copies;
  std::map<std::uint64_t, Texture> m_textures;
  std::map<std::uint64_t, std::pair<TPaletteP, bool>> m_palettes;
  std::shared_ptr<std::size_t> m_bytes = std::make_shared<std::size_t>(0);
  std::size_t m_limit                  = std::size_t(256) << 20;

  void letGo();
  std::shared_ptr<TRasterP> make(const TRasterP &like, const TDimension &size);
};

//! What Stage::RasterPainter puts into it, to be drawn a tile at a time.
/*!
  A tile's pixels are those that a painter gives that draws the frame on a
  raster of the tile's size, with its origin where the tile has it.
*/
class DVAPI FrozenFrame {
public:
  //! \p area: the pixels that can be asked for, in the coordinates the
  //! painter draws in; \p origin: where the view's (0, 0) is in them.
  //! Without \p copies the scene's own rasters are used: only for drawing
  //! before the scene changes.
  FrozenFrame(const TCanvasIRect &area, const TPointD &origin,
              RasterCopies *copies    = nullptr,
              const FrameParts *parts = nullptr);

  // For the painter
  void addCalls(const std::function<void(TCanvas &)> &draw, int part);
  void addRaster(const FrozenRaster &raster, int part, int column);
  //! What \p column was drawn with in the last addCalls() is not to stay.
  void setShared(int column);
  //! What comes next is drawn on the rasters so far.
  void endRasters();
  TPaletteP frozen(TPalette *palette) const;

  //! What is recorded is counted from the view's (0, 0): the pixels of the
  //! area, and up to one more around.
  static TCanvasIRect recorded(const TCanvasIRect &area, const TPointD &origin);

  //! Not everything could be copied: draw at once. The columns whose rasters
  //! are the scene's.
  bool isShared() const { return !m_copies || !m_sharedColumns.empty(); }
  const std::vector<int> &sharedColumns() const { return m_sharedColumns; }
  //! What the pictures inside the drawings take.
  std::size_t bytes() const { return m_bytes; }

  //! For draw(): two rasters of the tile's size.
  struct Scratch {
    TRaster32P m_frame, m_group;
  };

  //! A tile with the parts of the frame below one of them, to go on from
  //! while that and those above it change. Threads may use it at the same
  //! time; the first one draws it.
  class DVAPI Below {
    friend class FrozenFrame;
    const int m_part;
    const std::shared_ptr<TRasterP> m_frame, m_group;
    std::mutex m_mutex;
    bool m_isDrawn = false, m_isEmpty = true, m_isGroup = false;

  public:
    //! The rasters have the tile's size.
    Below(int part, std::shared_ptr<TRasterP> frame,
          std::shared_ptr<TRasterP> group)
        : m_part(part), m_frame(std::move(frame)), m_group(std::move(group)) {}
  };
  //! Whether the part and the last one below it are put together before they
  //! go on the others: a Below needs a second raster then.
  bool isInGroup(int part) const;

  //! Puts the frame over what \p ras has: the tile whose bottom left corner
  //! is \p corner. The pixels outside of \p only may be wrong afterwards.
  //! \p below: of this tile, and of a frame that has the same parts there.
  void draw(const TRaster32P &ras, const TPoint &corner, const TRect &only,
            Scratch &scratch, Below *below = nullptr) const;

private:
  // What has been put together so far
  struct State {
    TRaster32P m_frame, m_group;
    bool m_isEmpty = true, m_isGroup = false;
  };
  void put(State &state, int from, int to, const TPoint &corner,
           const TRect &only) const;
  int itemsBelow(int part) const;

  struct Item {
    int m_part = 0;
    std::vector<TCanvasSplitter::Piece> m_pieces;
    FrozenRaster m_raster;
    std::shared_ptr<const TRasterP> m_copy;
    bool m_isRaster = false, m_isLast = false;
  };
  TCanvasIRect m_recorded;
  TPointD m_origin;
  RasterCopies *m_copies;
  const FrameParts *m_parts;
  std::vector<Item> m_items;
  std::vector<int> m_sharedColumns;
  std::size_t m_bytes = 0;
};

//! Draws what of \p pieces is seen in \p only of a tile. \p origin: where the
//! (0, 0) they are counted from is, from the tile's bottom left corner.
DVAPI void drawPieces(const std::vector<TCanvasSplitter::Piece> &pieces,
                      const TRaster32P &ras, const TPointD &origin,
                      const TRect &only);

}  // namespace Stage

#endif  // FROZENFRAME_H
