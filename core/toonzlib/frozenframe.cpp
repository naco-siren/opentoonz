#include "toonz/frozenframe.h"

#include "tcanvasutil.h"
#include "tcolorstyles.h"
#include "toonz/stageparts.h"
#include "tparallel.h"
#include "trastercm.h"
#include "trop.h"
#include "tvectorrasterizer.h"

#include <algorithm>
#include <cassert>
#include <cstring>

using namespace Stage;

namespace {

void copyPixels(const TRasterP &to, const TRasterP &from, const TRect &where) {
  const int size = from->getPixelSize();
  TParallel::forRows(where.y0, where.y1 + 1, where.getLx(),
                     [&](int first, int last) {
                       for (int y = first; y < last; ++y)
                         std::memcpy(to->getRawData(where.x0, y),
                                     from->getRawData(where.x0, y),
                                     std::size_t(where.getLx()) * size);
                     });
}

}  // namespace

//=============================================================================
// RasterCopies

std::shared_ptr<TRasterP> RasterCopies::make(const TRasterP &like,
                                             const TDimension &size) {
  const std::size_t bytes =
      std::size_t(size.lx) * size.ly * like->getPixelSize();
  if (*m_bytes + bytes > m_limit) {
    // those of the last snapshot that this one has not asked for (yet)
    letGo();
    if (*m_bytes + bytes > m_limit) return nullptr;
  }
  *m_bytes += bytes;
  const auto count = m_bytes;
  return std::shared_ptr<TRasterP>(new TRasterP(like->create(size.lx, size.ly)),
                                   [count, bytes](TRasterP *ras) {
                                     *count -= bytes;
                                     delete ras;
                                   });
}

void RasterCopies::begin() {
  for (auto &copy : m_copies) copy.second.isUsed = false;
  for (auto &texture : m_textures) texture.second.isUsed = false;
  for (auto &palette : m_palettes) palette.second.second = false;
}

void RasterCopies::letGo() {
  for (auto it = m_copies.begin(); it != m_copies.end();)
    it = it->second.isUsed ? std::next(it) : m_copies.erase(it);
  for (auto it = m_textures.begin(); it != m_textures.end();)
    it = it->second.isUsed ? std::next(it) : m_textures.erase(it);
}

void RasterCopies::end() {
  letGo();
  for (auto it = m_palettes.begin(); it != m_palettes.end();)
    it = it->second.second ? std::next(it) : m_palettes.erase(it);
}

void RasterCopies::clear() {
  m_copies.clear();
  m_textures.clear();
  m_palettes.clear();
}

std::shared_ptr<const TRasterP> RasterCopies::get(
    const TImage *image, const TRasterP &raster,
    const std::vector<std::uint64_t> &tiles) {
  Copy &copy  = m_copies[image];
  copy.isUsed = true;
  if (copy.raster && ((*copy.raster)->getSize() != raster->getSize() ||
                      (*copy.raster)->getPixelSize() != raster->getPixelSize()))
    copy = Copy(), copy.isUsed = true;
  if (copy.raster && copy.tiles == tiles) return copy.raster;

  raster->lock();
  if (copy.raster && copy.raster.use_count() == 1) {
    // nobody reads it: only what has changed
    FramePart where;
    where.m_size = raster->getSize();
    for (int i = 0; i < (int)tiles.size(); ++i)
      if (copy.tiles[i] != tiles[i])
        copyPixels(*copy.raster, raster, where.whereTile(i));
  } else {
    copy.raster = nullptr;  // an old snapshot's from now on
    copy.raster = make(raster, raster->getSize());
    if (copy.raster) copyPixels(*copy.raster, raster, raster->getBounds());
  }
  raster->unlock();
  if (!copy.raster) {
    m_copies.erase(image);
    return nullptr;
  }
  copy.tiles = tiles;
  return copy.raster;
}

std::shared_ptr<const TRasterP> RasterCopies::getTexture(
    std::uint64_t slot, std::uint64_t content, const TDimension &size,
    const std::function<void(const TRaster32P &)> &paint) {
  Texture &texture = m_textures[slot];
  texture.isUsed   = true;
  if (texture.raster && (*texture.raster)->getSize() == size) {
    if (content && texture.content == content) return texture.raster;
    // (one that a snapshot has stays as it is)
    if (texture.raster.use_count() != 1) texture.raster = nullptr;
  } else
    texture.raster = nullptr;
  if (!texture.raster) texture.raster = make(TRaster32P(1, 1), size);
  if (!texture.raster) {
    m_textures.erase(slot);
    return nullptr;
  }
  texture.content = content;
  paint(TRaster32P(*texture.raster));
  return texture.raster;
}

TPaletteP RasterCopies::get(TPalette *palette) {
  std::vector<TPixel32> colors(palette->getStyleCount());
  for (int i = 0; i < (int)colors.size(); ++i)
    colors[i] = palette->getStyle(i)->getAverageColor();
  std::pair<TPaletteP, bool> &copy =
      m_palettes[canvasHash(colors.data(), colors.size() * sizeof(TPixel32))];
  copy.second = true;
  if (copy.first) return copy.first;
  copy.first = new TPalette();
  for (int i = 0; i < (int)colors.size(); ++i)
    if (i < copy.first->getStyleCount())
      copy.first->setStyle(i, colors[i]);
    else
      copy.first->addStyle(colors[i]);
  return copy.first;
}

//=============================================================================
// FrozenFrame

FrozenFrame::FrozenFrame(const TCanvasIRect &area, const TPointD &origin,
                         RasterCopies *copies, const FrameParts *parts)
    : m_recorded(recorded(area, origin))
    , m_origin(origin)
    , m_copies(copies)
    , m_parts(parts) {}

TCanvasIRect FrozenFrame::recorded(const TCanvasIRect &area,
                                   const TPointD &origin) {
  return TCanvasIRect(tfloor(area.x0 - origin.x), tfloor(area.y0 - origin.y),
                      tceil(area.x1 - origin.x), tceil(area.y1 - origin.y));
}

void FrozenFrame::addCalls(const std::function<void(TCanvas &)> &draw,
                           int part) {
  TCanvasSplitter splitter(m_recorded);
  draw(splitter);
  Item item;
  item.m_part   = part;
  item.m_pieces = splitter.takePieces();
  m_bytes += splitter.copiedBytes();
  m_items.push_back(std::move(item));
}

TPaletteP FrozenFrame::frozen(TPalette *palette) const {
  RasterCopies once;
  return m_copies ? m_copies->get(palette) : once.get(palette);
}

void FrozenFrame::addRaster(const FrozenRaster &raster, int part, int column) {
  Item item;
  item.m_part     = part;
  item.m_isRaster = true;
  item.m_raster   = raster;
  if (m_copies) {
    const FramePart &about = m_parts->m_parts[part];
    item.m_copy = m_copies->get(about.m_image, raster.m_raster, about.m_tiles);
    if (item.m_copy)
      item.m_raster.m_raster = *item.m_copy;
    else
      setShared(column);
  }
  m_items.push_back(std::move(item));
}

void FrozenFrame::setShared(int column) {
  if (std::find(m_sharedColumns.begin(), m_sharedColumns.end(), column) ==
      m_sharedColumns.end())
    m_sharedColumns.push_back(column);
}

void FrozenFrame::endRasters() {
  if (!m_items.empty()) m_items.back().m_isLast = true;
}

int FrozenFrame::itemsBelow(int part) const {
  int n = 0;
  while (n < (int)m_items.size() && m_items[n].m_part < part) ++n;
  return n;
}

bool FrozenFrame::isInGroup(int part) const {
  const int n = itemsBelow(part);
  return n > 0 && m_items[n - 1].m_isRaster && !m_items[n - 1].m_isLast;
}

void FrozenFrame::draw(const TRaster32P &ras, const TPoint &corner,
                       const TRect &only, Scratch &scratch,
                       Below *below) const {
  for (TRaster32P *r : {&scratch.m_frame, &scratch.m_group})
    if (!*r || (*r)->getSize() != ras->getSize())
      *r = TRaster32P(ras->getSize());
  const auto part = [&](const TRaster32P &r) {
    return r->extract(only.x0, only.y0, only.x1, only.y1);
  };
  State state;
  state.m_frame = scratch.m_frame, state.m_group = scratch.m_group;
  int from = 0;
  if (below) {
    from = itemsBelow(below->m_part);
    std::lock_guard<std::mutex> lock(below->m_mutex);
    State kept;
    kept.m_frame = *below->m_frame;
    if (below->m_group) kept.m_group = *below->m_group;
    if (!below->m_isDrawn) {
      if (!kept.m_group) kept.m_group = scratch.m_group;
      put(kept, 0, from, corner, ras->getBounds());
      below->m_isDrawn = true;
      below->m_isEmpty = kept.m_isEmpty;
      below->m_isGroup = kept.m_isGroup;
      assert(!kept.m_isGroup || below->m_group);
    }
    state.m_isEmpty = below->m_isEmpty;
    state.m_isGroup = below->m_isGroup;
    if (!state.m_isEmpty) part(state.m_frame)->copy(part(kept.m_frame));
    if (state.m_isGroup) part(state.m_group)->copy(part(kept.m_group));
  }
  put(state, from, (int)m_items.size(), corner, only);
  if (!state.m_isEmpty) TRop::over(part(ras), part(state.m_frame));
}

void FrozenFrame::put(State &state, int from, int to, const TPoint &corner,
                      const TRect &only) const {
  const TRect bounds = state.m_frame->getBounds();
  const auto part    = [&](const TRaster32P &r) {
    return r->extract(only.x0, only.y0, only.x1, only.y1);
  };
  const TPointD origin = m_origin - convert(corner);

  // the frame on a layer of its own, and the rasters that come one after the
  // other on one of theirs: as ToonzScene::drawFrame() and
  // RasterPainter::flushRasterImages()
  const auto openFrame = [&] {
    if (state.m_isEmpty) part(state.m_frame)->clear();
    state.m_isEmpty = false;
  };
  for (int i = from; i < to; ++i) {
    const Item &item = m_items[i];
    if (!item.m_isRaster) {
      if (item.m_pieces.empty()) continue;
      openFrame();
      drawPieces(item.m_pieces, state.m_frame, origin, only);
      continue;
    }
    const FrozenRaster &r = item.m_raster;
    const TRasterP &from  = r.m_raster;
    const TAffine aff     = TTranslation(origin) * r.m_placed *
                            TTranslation(r.m_shift) * TTranslation(0.5, 0.5);
    const TRectD box =
        (aff * TRectD(-1, -1, from->getLx() + 1, from->getLy() + 1)).enlarge(2);
    if (box.overlaps(convert(bounds))) {
      if (!state.m_isGroup) part(state.m_group)->clear();
      state.m_isGroup = true;
      if (const TRaster32P from32 = from)
        TRop::quickPut(state.m_group, from32, aff, r.m_color, r.m_doPremultiply,
                       r.m_whiteTransp, r.m_isFirstColumn, r.m_isDarkened,
                       &only);
      else if (const TRasterGR8P fromGr = from)
        TRop::quickPut(state.m_group, fromGr, aff, r.m_color, false, false,
                       false, false, &only);
      else if (const TRasterCM32P fromCm = from)
        TRop::quickPut(state.m_group, fromCm, r.m_palette, aff, r.m_color,
                       r.m_inksOnly, &only);
    }
    if (item.m_isLast && state.m_isGroup) {
      openFrame();
      TRop::over(part(state.m_frame), part(state.m_group));
      state.m_isGroup = false;
    }
  }
}

//-----------------------------------------------------------------------------

void Stage::drawPieces(const std::vector<TCanvasSplitter::Piece> &pieces,
                       const TRaster32P &ras, const TPointD &origin,
                       const TRect &only) {
  const TCanvasIRect where = FrozenFrame::recorded(toCanvas(only), origin);
  std::vector<const TCanvasSplitter::Piece *> seen;  // the last one first
  for (auto piece = pieces.rbegin(); piece != pieces.rend(); ++piece) {
    if (!piece->touches(where)) continue;
    seen.push_back(&*piece);
    if (piece->covers(where)) break;
  }
  if (seen.empty()) return;
  const TCanvasAffine toTile = TCanvasAffine::translation(origin.x, origin.y);
  TVectorRasterizer::drawOnCanvas(ras, [&](TCanvas &canvas) {
    for (auto piece = seen.rbegin(); piece != seen.rend(); ++piece)
      (*piece)->draw(canvas, toTile);
  });
}
