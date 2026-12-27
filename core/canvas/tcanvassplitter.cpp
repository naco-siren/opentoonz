#include "canvas/tcanvassplitter.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace {
// The picture in squares, for telling what touches what
const int kLeastSquare = 16, kSquares = 128;  // pixels; along the longer side
// Around a piece, for a layer that is put down with nothing at its edges
const int kMargin = 2;
}  // namespace

void TCanvasSplitter::Piece::draw(TCanvas &canvas) const {
  // The transforms one by one, as the drawing had them: a canvas that works
  // in single precision rounds after each.
  canvas.save();
  for (const TCanvasAffine &aff : *m_concats) canvas.concat(aff);
  m_list.replay(canvas);
  canvas.restore();
}

void TCanvasSplitter::Piece::draw(TCanvas &canvas,
                                  const TCanvasAffine &toCanvas) const {
  canvas.save();
  const std::size_t count = m_concats->size();
  canvas.concat(count ? toCanvas * m_concats->front() : toCanvas);
  for (std::size_t i = 1; i < count; ++i) canvas.concat((*m_concats)[i]);
  m_list.replay(canvas);
  canvas.restore();
}

//-----------------------------------------------------------------------------

TCanvasSplitter::TCanvasSplitter(const TCanvasIRect &device)
    : TCanvasBoundsKeeper(device, TCanvasAffine())
    , m_concats(1, std::make_shared<std::vector<TCanvasAffine>>())
    , m_square(std::max(kLeastSquare,
                        std::max(device.width(), device.height()) / kSquares))
    , m_across(std::max(device.width(), 0) / m_square + 1)
    , m_last(
          std::size_t(m_across) * (std::max(device.height(), 0) / m_square + 1),
          -1) {}

std::vector<TCanvasSplitter::Piece> TCanvasSplitter::takePieces() {
  if (m_openAt >= 0) close(std::move(m_open)), m_openAt = -1;
  return std::move(m_pieces);
}

void TCanvasSplitter::close(Piece &&piece) {
  if (piece.m_where.isEmpty()) return;
  const TCanvasIRect all = deviceBounds();
  const TCanvasIRect r   = intersectRects(
      TCanvasIRect(piece.m_where.x0 - kMargin, piece.m_where.y0 - kMargin,
                   piece.m_where.x1 + kMargin, piece.m_where.y1 + kMargin),
      all);
  const int index = (int)m_pieces.size();
  std::vector<int> before;
  for (int y = (r.y0 - all.y0) / m_square; y <= (r.y1 - 1 - all.y0) / m_square;
       ++y)
    for (int x = (r.x0 - all.x0) / m_square;
         x <= (r.x1 - 1 - all.x0) / m_square; ++x) {
      int &last = m_last[std::size_t(y) * m_across + x];
      // the same one many times, one after the other
      if (last >= 0 && (before.empty() || before.back() != last))
        before.push_back(last);
      last = index;
    }
  std::sort(before.begin(), before.end());
  before.erase(std::unique(before.begin(), before.end()), before.end());
  for (int earlier : before) m_pieces[earlier].m_next.push_back(index);
  piece.m_waitsFor = (int)before.size();
  m_pieces.push_back(std::move(piece));
}

void TCanvasSplitter::open() {
  if (m_openAt >= 0) return;
  m_open           = Piece();
  m_open.m_concats = m_concats.back();
  m_openAt         = saveCount();
}

void TCanvasSplitter::add(TCanvasOp op, const TCanvasIRect &where) {
  const TCanvasIRect seen = intersectRects(where, clip());
  if (seen.isEmpty()) return;
  if (m_openAt >= 0) {
    m_open.m_list.ops.push_back(std::move(op));
    m_open.m_where = uniteRects(m_open.m_where, seen);
    return;
  }
  Piece piece;
  piece.m_concats = m_concats.back();
  piece.m_where   = seen;
  piece.m_list.ops.push_back(std::move(op));
  close(std::move(piece));
}

//-----------------------------------------------------------------------------

// The pixels of an image nobody keeps are only there during the call.
TCanvasImage TCanvasSplitter::keep(const TCanvasImage &image) {
  if (image.isEmpty() || image.keepAlive) return image;
  TCanvasImage kept        = image;
  const std::size_t length = (std::size_t)image.width * 4;
  std::uint64_t h          = canvasHash(&image.width, sizeof image.width);
  for (int y = 0; y < image.height; ++y)
    h = canvasHash(static_cast<const char *>(image.pixels) + y * image.rowBytes,
                   length, h);
  kept.rowBytes = (std::ptrdiff_t)length;
  for (const auto &pixels : m_pixels)
    if (pixels.first == h) kept.keepAlive = pixels.second;
  if (!kept.keepAlive) {
    const auto copy =
        std::make_shared<std::vector<char>>(length * image.height);
    for (int y = 0; y < image.height; ++y)
      std::memcpy(copy->data() + y * length,
                  static_cast<const char *>(image.pixels) + y * image.rowBytes,
                  length);
    kept.keepAlive = std::shared_ptr<const void>(copy, copy->data());
    m_pixels.emplace_back(h, kept.keepAlive);
    m_copiedBytes += copy->size();
  }
  kept.pixels = kept.keepAlive.get();
  return kept;
}

TCanvasPaint TCanvasSplitter::keep(const TCanvasPaint &paint) {
  TCanvasPaint kept = paint;
  if (paint.shader.kind == TCanvasShader::Kind::Image)
    kept.shader.image = keep(paint.shader.image);
  return kept;
}

//-----------------------------------------------------------------------------

void TCanvasSplitter::onSave() {
  TCanvasBoundsKeeper::onSave();
  m_concats.push_back(m_concats.back());
  if (m_openAt >= 0) m_open.m_list.ops.push_back(TCanvasOpSave());
}

void TCanvasSplitter::onRestore() {
  TCanvasBoundsKeeper::onRestore();
  m_concats.pop_back();
  if (m_openAt < 0) return;
  // the clip was set after as many save() calls as there were until now
  if ((int)m_concats.size() == m_openAt) {
    m_openAt = -1;
    close(std::move(m_open));
  } else
    m_open.m_list.ops.push_back(TCanvasOpRestore());
}

void TCanvasSplitter::onConcat(const TCanvasAffine &aff) {
  auto concats =
      std::make_shared<std::vector<TCanvasAffine>>(*m_concats.back());
  concats->push_back(aff);
  m_concats.back() = concats;
  if (m_openAt >= 0) m_open.m_list.ops.push_back(TCanvasOpConcat{aff});
}

void TCanvasSplitter::onClipPath(const TCanvasPath &path, TCanvasFillRule rule,
                                 TCanvasClipOp op, bool antialias) {
  open();
  m_open.m_list.ops.push_back(TCanvasOpClipPath{path, rule, op, antialias});
  if (op == TCanvasClipOp::Intersect) clipTo(boundsOf(path, TCanvasPaint()));
}

void TCanvasSplitter::onClipMesh(const TCanvasMesh &mesh, TCanvasClipOp op) {
  open();
  m_open.m_list.ops.push_back(TCanvasOpClipMesh{mesh, op});
  if (op == TCanvasClipOp::Intersect) clipTo(boundsOf(mesh, TCanvasPaint()));
}

void TCanvasSplitter::onFillPath(const TCanvasPath &path, TCanvasFillRule rule,
                                 const TCanvasPaint &paint) {
  add(TCanvasOpFillPath{path, rule, keep(paint)}, boundsOf(path, paint));
}

void TCanvasSplitter::onFillPathAndClip(const TCanvasPath &path,
                                        TCanvasFillRule rule,
                                        const TCanvasPaint &paint) {
  open();
  const TCanvasIRect where = boundsOf(path, paint);
  m_open.m_list.ops.push_back(
      TCanvasOpFillPathAndClip{path, rule, keep(paint)});
  m_open.m_where = uniteRects(m_open.m_where, intersectRects(where, clip()));
  clipTo(where);
}

void TCanvasSplitter::onStrokePath(const TCanvasPath &path,
                                   const TCanvasPen &pen,
                                   const TCanvasPaint &paint) {
  add(TCanvasOpStrokePath{path, pen, keep(paint)}, boundsOf(path, pen));
}

void TCanvasSplitter::onDrawMesh(const TCanvasMesh &mesh,
                                 const TCanvasPaint &paint) {
  add(TCanvasOpDrawMesh{mesh, keep(paint)}, boundsOf(mesh, paint));
}

void TCanvasSplitter::onDrawImage(const TCanvasImage &image,
                                  const TCanvasAffine &imageToLocal,
                                  const TCanvasImageOptions &options) {
  add(TCanvasOpDrawImage{keep(image), imageToLocal, options},
      boundsOf(image, imageToLocal));
}
