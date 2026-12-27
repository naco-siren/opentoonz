#include "toonz/viewer/toollayer.h"

#include "canvas/tcanvaspart.h"
#include "canvas/tcanvassplitter.h"
#include "tcanvasutil.h"
#include "toonz/frozenframe.h"
#include "tparallel.h"

#include <algorithm>
#include <map>

namespace {

const int kSize = ViewerPicture::Tiles::c_size;

// Nothing has been drawn there: \p black is still black, \p white white
bool isUntouched(const TPixel32 &black, const TPixel32 &white) {
  return black.r == 0 && black.g == 0 && black.b == 0 && white.r == 255 &&
         white.g == 255 && white.b == 255;
}

// The pixels that something has been drawn on
TRect used(const TRaster32P &black, const TRaster32P &white) {
  TRect r;
  for (int y = 0; y < black->getLy(); ++y) {
    const TPixel32 *on = black->pixels(y), *off = white->pixels(y);
    int from = 0, to = black->getLx();
    while (from < to && isUntouched(on[from], off[from])) ++from;
    if (from == to) continue;
    while (isUntouched(on[to - 1], off[to - 1])) --to;
    const TRect line(from, y, to - 1, y);
    r = r.isEmpty() ? line : r + line;
  }
  return r;
}

typedef std::pair<int, int> At;

struct Tile {
  int black, white;  // in the store
  TRect used;
};

struct Scratch {
  TRaster32P black = TRaster32P(kSize, kSize), white = TRaster32P(kSize, kSize);
};

}  // namespace

struct ViewerPicture::ToolLayer::Imp {
  TileStore &m_store;
  int m_lastId = 0;
  TDimension m_size;
  std::map<At, Tile> m_tiles;
  TCanvasTrace::Calls m_calls;
  std::vector<Place> m_places;
  std::vector<Scratch> m_scratch;

  explicit Imp(TileStore &store) : m_store(store) {}
  ~Imp() { clear(); }

  void drop(const Tile &tile) {
    m_store.drop(tile.black);
    m_store.drop(tile.white);
  }
  void clear() {
    for (const auto &t : m_tiles) drop(t.second);
    m_tiles.clear();
    m_calls.clear();
    m_places.clear();
    m_scratch.clear();
  }

  void update(const std::vector<TCanvasSplitter::Piece> &pieces) {
    TCanvasTrace trace(toCanvas(TRect(m_size)));
    for (const auto &piece : pieces) piece.draw(trace);
    const TCanvasTrace::Calls calls = trace.takeCalls();
    const TCanvasIRect changed      = intersectRects(
        TCanvasTrace::difference(m_calls, calls), toCanvas(TRect(m_size)));
    m_calls = calls;
    if (changed.isEmpty()) return;

    std::vector<At> touched;
    for (int y = changed.y0 / kSize; y <= (changed.y1 - 1) / kSize; ++y)
      for (int x = changed.x0 / kSize; x <= (changed.x1 - 1) / kSize; ++x) {
        const TCanvasIRect tile(x * kSize, y * kSize, (x + 1) * kSize,
                                (y + 1) * kSize);
        if (m_tiles.count(At(x, y)) ||
            std::any_of(calls.begin(), calls.end(),
                        [&](const TCanvasTrace::Call &call) {
                          return !intersectRects(call.where, tile).isEmpty();
                        }))
          touched.push_back(At(x, y));
      }
    const int each = 2 * TParallel::threadCount();
    std::vector<TRect> inUse(each);
    for (int from = 0; from < (int)touched.size(); from += each) {
      const int n = std::min(each, (int)touched.size() - from);
      if ((int)m_scratch.size() < n) m_scratch.resize(n);
      TParallel::forEach(n, [&](int i) {
        const At &at           = touched[from + i];
        const Scratch &scratch = m_scratch[i];
        const TPointD origin(-at.first * kSize, -at.second * kSize);
        scratch.black->fill(TPixel32::Black);
        scratch.white->fill(TPixel32::White);
        for (const TRaster32P &ras : {scratch.black, scratch.white})
          Stage::drawPieces(pieces, ras, origin, ras->getBounds());
        inUse[i] = used(scratch.black, scratch.white);
      });
      for (int i = 0; i < n; ++i) {
        const auto there       = m_tiles.find(touched[from + i]);
        const Scratch &scratch = m_scratch[i];
        if (inUse[i].isEmpty()) {
          if (there == m_tiles.end()) continue;
          drop(there->second);
          m_tiles.erase(there);
        } else if (there == m_tiles.end()) {
          const Tile tile{m_lastId - 1, m_lastId - 2, inUse[i]};
          m_lastId -= 2;
          m_tiles[touched[from + i]] = tile;
          m_store.make(tile.black, scratch.black);
          m_store.make(tile.white, scratch.white);
        } else {
          // where it was, and where it is
          Tile &tile        = there->second;
          const TRect where = tile.used + inUse[i];
          m_store.change(tile.black, where, scratch.black);
          m_store.change(tile.white, where, scratch.white);
          tile.used = inUse[i];
        }
      }
    }
  }
};

//-----------------------------------------------------------------------------

ViewerPicture::ToolLayer::ToolLayer(TileStore &store) : m_imp(new Imp(store)) {}

ViewerPicture::ToolLayer::~ToolLayer() {}

void ViewerPicture::ToolLayer::draw(const TDimension &size,
                                    const Kept::Paint &paint) {
  Imp &imp = *m_imp;
  if (imp.m_size != size) imp.clear();
  imp.m_size = size;
  // recorded, and drawn from that: the tool draws once
  TCanvasSplitter canvas(toCanvas(TRect(size)));
  if (paint) {
    canvas.save();
    canvas.concat(TCanvasAffine::translation(0.5 * size.lx, 0.5 * size.ly));
    paint(canvas);
    canvas.restore();
  }
  imp.update(canvas.takePieces());
  imp.m_places.clear();
  for (const auto &t : imp.m_tiles)
    imp.m_places.push_back(
        {t.second.black, t.second.white,
         TPoint(t.first.first * kSize, t.first.second * kSize)});
}

const std::vector<ViewerPicture::ToolLayer::Place> &
ViewerPicture::ToolLayer::places() const {
  return m_imp->m_places;
}

std::size_t ViewerPicture::ToolLayer::bytes() const {
  return m_imp->m_tiles.size() * 2 * kSize * kSize * sizeof(TPixel32);
}

void ViewerPicture::ToolLayer::clear() { m_imp->clear(); }
