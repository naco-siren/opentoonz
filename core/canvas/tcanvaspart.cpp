#include "canvas/tcanvaspart.h"

#include <algorithm>
#include <cmath>
#include <cstring>

TCanvasIRect uniteRects(const TCanvasIRect &a, const TCanvasIRect &b) {
  if (a.isEmpty()) return b;
  if (b.isEmpty()) return a;
  return TCanvasIRect(std::min(a.x0, b.x0), std::min(a.y0, b.y0),
                      std::max(a.x1, b.x1), std::max(a.y1, b.y1));
}

TCanvasIRect intersectRects(const TCanvasIRect &a, const TCanvasIRect &b) {
  const TCanvasIRect r(std::max(a.x0, b.x0), std::max(a.y0, b.y0),
                       std::min(a.x1, b.x1), std::min(a.y1, b.y1));
  return r.isEmpty() ? TCanvasIRect() : r;
}

//=============================================================================
// Hashing

namespace {

const std::uint64_t kMul1 = 0x9E3779B97F4A7C15ull,
                    kMul2 = 0xC2B2AE3D27D4EB4Full;

inline std::uint64_t mix(std::uint64_t h, std::uint64_t word) {
  h = (h ^ word) * kMul1;
  return h ^ (h >> 32);
}

inline std::uint64_t read8(const unsigned char *p) {
  std::uint64_t w;
  std::memcpy(&w, p, 8);
  return w;
}

}  // namespace

std::uint64_t canvasHash(const void *data, std::size_t size,
                         std::uint64_t seed) {
  const unsigned char *p = static_cast<const unsigned char *>(data);
  std::uint64_t h        = mix(seed ^ kMul2, size);
  if (size >= 32) {
    // four at a time, none of which waits for the others
    std::uint64_t a = h, b = h + kMul1, c = h ^ kMul2, d = h - kMul2;
    for (; size >= 32; p += 32, size -= 32) {
      a = mix(a, read8(p));
      b = mix(b, read8(p + 8));
      c = mix(c, read8(p + 16));
      d = mix(d, read8(p + 24));
    }
    h = mix(mix(mix(a, b), c), d);
  }
  for (; size >= 8; p += 8, size -= 8) h = mix(h, read8(p));
  if (size > 0) {
    std::uint64_t last = 0;
    std::memcpy(&last, p, size);
    h = mix(h, last);
  }
  return h * kMul2 ^ (h >> 29);
}

namespace {

std::uint64_t add(std::uint64_t h, double v) {
  std::uint64_t w;
  std::memcpy(&w, &v, 8);
  return mix(h, w);
}
std::uint64_t add(std::uint64_t h, std::int64_t v) {
  return mix(h, (std::uint64_t)v);
}
std::uint64_t add(std::uint64_t h, int v) { return add(h, (std::int64_t)v); }

template <class T>
std::uint64_t addAll(std::uint64_t h, const std::vector<T> &v) {
  // none of the types has bytes between its members
  return canvasHash(v.data(), v.size() * sizeof(T), h);
}

std::uint64_t add(std::uint64_t h, const TCanvasAffine &a) {
  h = add(add(add(h, a.a11), a.a12), a.a13);
  return add(add(add(h, a.a21), a.a22), a.a23);
}

std::uint64_t add(std::uint64_t h, const TCanvasColor &c) {
  static_assert(sizeof(TCanvasColor) == 16, "hashed as bytes");
  return canvasHash(&c, sizeof c, h);
}

std::uint64_t add(std::uint64_t h, const TCanvasPath &path) {
  static_assert(sizeof(TCanvasPoint) == 16, "hashed as bytes");
  return addAll(addAll(h, path.verbs()), path.points());
}

std::uint64_t add(std::uint64_t h, const TCanvasMesh &mesh) {
  h = add(add(h, (int)mesh.mode), (int)mesh.smoothEdges);
  return addAll(addAll(addAll(h, mesh.positions), mesh.colors), mesh.uvs);
}

std::uint64_t add(std::uint64_t h, const TCanvasImage &image) {
  h = add(add(h, image.width), image.height);
  h = add(h, (int)image.premultiplied);
  if (image.isEmpty()) return h;
  if (image.content) return canvasHash(&image.content, sizeof image.content, h);
  for (int y = 0; y < image.height; ++y)
    h = canvasHash(static_cast<const char *>(image.pixels) +
                       (std::ptrdiff_t)y * image.rowBytes,
                   (std::size_t)image.width * 4, h);
  return h;
}

std::uint64_t add(std::uint64_t h, const TCanvasPaint &paint) {
  h = add(add(h, paint.color), (int)paint.antialias);
  h = add(add(h, paint.growDevice), (int)paint.blend);

  const TCanvasShader &shader = paint.shader;
  h                           = add(h, (int)shader.kind);
  if (shader.kind == TCanvasShader::Kind::None) return h;
  if (shader.kind == TCanvasShader::Kind::Image) {
    h = add(add(h, shader.image), shader.imageToLocal);
    return add(add(h, (int)shader.tile), (int)shader.filter);
  }
  h = add(add(add(h, shader.p0.x), shader.p0.y), shader.radius);
  h = add(add(h, shader.p1.x), shader.p1.y);
  for (const TCanvasGradientStop &stop : shader.stops)
    h = add(add(h, stop.offset), stop.color);
  return h;
}

std::uint64_t add(std::uint64_t h, const TCanvasPen &pen) {
  h = add(add(h, pen.width), (int)pen.unit);
  h = add(add(h, (int)pen.cap), (int)pen.join);
  return addAll(h, pen.dash);
}

}  // namespace

//=============================================================================
// TCanvasBoundsKeeper

namespace {

// Smooth edges reach half a pixel out; the rest is for what a backend works
// out in single precision.
const double kEdge = 2.0;

// As far as a line of half this width reaches from its path: to the tip of a
// mitred corner, which is cut at four times that (Skia's limit, and OpenGL
// has no corners).
double reach(const TCanvasPen &pen) {
  return 0.5 * pen.width * (pen.join == TCanvasPen::Join::Miter ? 4.0 : 1.5);
}

// How much longer the longest vector gets, at most.
double stretch(const TCanvasAffine &a) {
  return std::sqrt(a.a11 * a.a11 + a.a12 * a.a12 + a.a21 * a.a21 +
                   a.a22 * a.a22);
}

}  // namespace

TCanvasBoundsKeeper::TCanvasBoundsKeeper(const TCanvasIRect &device,
                                         const TCanvasAffine &base)
    : TCanvas(base), m_device(device), m_clips(1, device) {}

void TCanvasBoundsKeeper::onSave() { m_clips.push_back(m_clips.back()); }

void TCanvasBoundsKeeper::onRestore() { m_clips.pop_back(); }

void TCanvasBoundsKeeper::clipTo(const TCanvasIRect &rect) {
  m_clips.back() = intersectRects(m_clips.back(), rect);
}

TCanvasIRect TCanvasBoundsKeeper::boundsOf(
    const std::vector<TCanvasPoint> &points, double margin) const {
  if (points.empty()) return TCanvasIRect();
  const TCanvasAffine &aff = transform();
  const TCanvasPoint first = aff * points[0];
  double x0 = first.x, x1 = first.x, y0 = first.y, y1 = first.y;
  double sum = 0;  // not a number as soon as one of them is not
  for (const TCanvasPoint &point : points) {
    const TCanvasPoint p = aff * point;
    x0 = std::min(x0, p.x), x1 = std::max(x1, p.x);
    y0 = std::min(y0, p.y), y1 = std::max(y1, p.y);
    sum += p.x + p.y;
  }
  if (!std::isfinite(sum) || !std::isfinite(margin)) return m_device;
  // cut down to the device first: it may be anywhere
  x0 = std::max(x0 - margin, (double)m_device.x0);
  y0 = std::max(y0 - margin, (double)m_device.y0);
  x1 = std::min(x1 + margin, (double)m_device.x1);
  y1 = std::min(y1 + margin, (double)m_device.y1);
  if (!(x0 < x1) || !(y0 < y1)) return TCanvasIRect();
  return TCanvasIRect((int)std::floor(x0), (int)std::floor(y0),
                      (int)std::ceil(x1), (int)std::ceil(y1));
}

TCanvasIRect TCanvasBoundsKeeper::boundsOf(const TCanvasPath &path,
                                           const TCanvasPaint &paint) const {
  return boundsOf(path.points(), kEdge + std::max(paint.growDevice, 0.0));
}

double TCanvasBoundsKeeper::marginOf(const TCanvasPen &pen) const {
  const double scale =
      pen.unit == TCanvasPen::Unit::Device ? 1.0 : stretch(transform());
  return kEdge + reach(pen) * scale;
}

TCanvasIRect TCanvasBoundsKeeper::boundsOf(const TCanvasPath &path,
                                           const TCanvasPen &pen) const {
  return boundsOf(path.points(), marginOf(pen));
}

TCanvasIRect TCanvasBoundsKeeper::boundsOf(const TCanvasMesh &mesh,
                                           const TCanvasPaint &paint) const {
  return boundsOf(mesh.positions,
                  kEdge + 1.0 + std::max(paint.growDevice, 0.0));
}

TCanvasIRect TCanvasBoundsKeeper::boundsOf(
    const TCanvasImage &image, const TCanvasAffine &imageToLocal) const {
  const double w = image.width, h = image.height;
  return boundsOf(
      {imageToLocal * TCanvasPoint(0, 0), imageToLocal * TCanvasPoint(w, 0),
       imageToLocal * TCanvasPoint(w, h), imageToLocal * TCanvasPoint(0, h)},
      kEdge);
}

//=============================================================================
// TCanvasTrace

namespace {
enum Kind {
  ClipPath,
  ClipMesh,
  FillPath,
  FillAndClip,
  StrokePath,
  Mesh,
  Image
};
}

TCanvasTrace::TCanvasTrace(const TCanvasIRect &device,
                           const TCanvasAffine &base)
    : TCanvasBoundsKeeper(device, base), m_clipHashes(1, 0) {}

std::uint64_t TCanvasTrace::begin(int kind) const {
  return ::add(::add(m_clipHashes.back(), kind), transform());
}

void TCanvasTrace::add(std::uint64_t what, const TCanvasIRect &where) {
  const TCanvasIRect seen = intersectRects(where, clip());
  if (!seen.isEmpty()) m_calls.push_back({what, seen});
}

void TCanvasTrace::onSave() {
  TCanvasBoundsKeeper::onSave();
  m_clipHashes.push_back(m_clipHashes.back());
}

void TCanvasTrace::onRestore() {
  TCanvasBoundsKeeper::onRestore();
  m_clipHashes.pop_back();
}

void TCanvasTrace::onClipPath(const TCanvasPath &path, TCanvasFillRule rule,
                              TCanvasClipOp op, bool antialias) {
  std::uint64_t h     = ::add(::add(begin(ClipPath), path), (int)rule);
  m_clipHashes.back() = ::add(::add(h, (int)op), (int)antialias);
  if (op == TCanvasClipOp::Intersect) clipTo(boundsOf(path, TCanvasPaint()));
}

void TCanvasTrace::onClipMesh(const TCanvasMesh &mesh, TCanvasClipOp op) {
  m_clipHashes.back() = ::add(::add(begin(ClipMesh), mesh), (int)op);
  if (op == TCanvasClipOp::Intersect) clipTo(boundsOf(mesh, TCanvasPaint()));
}

void TCanvasTrace::onFillPath(const TCanvasPath &path, TCanvasFillRule rule,
                              const TCanvasPaint &paint) {
  add(::add(::add(::add(begin(FillPath), path), (int)rule), paint),
      boundsOf(path, paint));
}

void TCanvasTrace::onFillPathAndClip(const TCanvasPath &path,
                                     TCanvasFillRule rule,
                                     const TCanvasPaint &paint) {
  const std::uint64_t h =
      ::add(::add(::add(begin(FillAndClip), path), (int)rule), paint);
  const TCanvasIRect where = boundsOf(path, paint);
  add(h, where);
  m_clipHashes.back() = h;
  clipTo(where);
}

void TCanvasTrace::onStrokePath(const TCanvasPath &path, const TCanvasPen &pen,
                                const TCanvasPaint &paint) {
  add(::add(::add(::add(begin(StrokePath), path), pen), paint),
      boundsOf(path, pen));
}

void TCanvasTrace::onDrawMesh(const TCanvasMesh &mesh,
                              const TCanvasPaint &paint) {
  add(::add(::add(begin(Mesh), mesh), paint), boundsOf(mesh, paint));
}

void TCanvasTrace::onDrawImage(const TCanvasImage &image,
                               const TCanvasAffine &imageToLocal,
                               const TCanvasImageOptions &options) {
  const std::uint64_t h = ::add(::add(begin(Image), image), imageToLocal);
  add(::add(::add(h, (int)options.filter), options.opacity),
      boundsOf(image, imageToLocal));
}

TCanvasIRect TCanvasTrace::bounds(const Calls &calls) {
  TCanvasIRect all;
  for (const Call &call : calls) all = uniteRects(all, call.where);
  return all;
}

TCanvasIRect TCanvasTrace::difference(const Calls &a, const Calls &b) {
  TCanvasIRect where;
  if (a.size() == b.size()) {
    for (std::size_t i = 0; i < a.size(); ++i)
      if (a[i].what != b[i].what)
        where = uniteRects(where, uniteRects(a[i].where, b[i].where));
    return where;
  }
  // Some have come or gone: whatever is between the ones that are the same
  // at the beginning and at the end.
  const std::size_t least = std::min(a.size(), b.size());
  std::size_t first = 0, last = 0;
  while (first < least && a[first].what == b[first].what) ++first;
  while (first + last < least &&
         a[a.size() - 1 - last].what == b[b.size() - 1 - last].what)
    ++last;
  for (std::size_t i = first; i + last < a.size(); ++i)
    where = uniteRects(where, a[i].where);
  for (std::size_t i = first; i + last < b.size(); ++i)
    where = uniteRects(where, b[i].where);
  return where;
}

//=============================================================================
// TCanvasPart

TCanvasPart::TCanvasPart(TCanvas &target, const TCanvasIRect &only)
    : TCanvasBoundsKeeper(target.deviceBounds(), target.transform())
    , m_target(target)
    , m_only(only) {}

TCanvasPart::~TCanvasPart() {
  while (m_saved > 0) m_target.restore(), --m_saved;
}

bool TCanvasPart::shows(const TCanvasIRect &where) {
  const TCanvasIRect seen = intersectRects(where, clip());
  if (intersectRects(seen, m_only).isEmpty()) return false;
  m_touched = uniteRects(m_touched, seen);
  return true;
}

void TCanvasPart::onSave() {
  TCanvasBoundsKeeper::onSave();
  m_target.save();
  ++m_saved;
}

void TCanvasPart::onRestore() {
  TCanvasBoundsKeeper::onRestore();
  m_target.restore();
  --m_saved;
}

void TCanvasPart::onConcat(const TCanvasAffine &aff) { m_target.concat(aff); }

// A clip that leaves nothing of the rectangle need not be handed on: neither
// will what is drawn in it.

void TCanvasPart::onClipPath(const TCanvasPath &path, TCanvasFillRule rule,
                             TCanvasClipOp op, bool antialias) {
  if (op == TCanvasClipOp::Intersect) clipTo(boundsOf(path, TCanvasPaint()));
  if (!intersectRects(clip(), m_only).isEmpty())
    m_target.clipPath(path, rule, op, antialias);
}

void TCanvasPart::onClipMesh(const TCanvasMesh &mesh, TCanvasClipOp op) {
  if (op == TCanvasClipOp::Intersect) clipTo(boundsOf(mesh, TCanvasPaint()));
  if (!intersectRects(clip(), m_only).isEmpty()) m_target.clipMesh(mesh, op);
}

void TCanvasPart::onFillPath(const TCanvasPath &path, TCanvasFillRule rule,
                             const TCanvasPaint &paint) {
  if (shows(boundsOf(path, paint))) m_target.fillPath(path, rule, paint);
}

void TCanvasPart::onFillPathAndClip(const TCanvasPath &path,
                                    TCanvasFillRule rule,
                                    const TCanvasPaint &paint) {
  const TCanvasIRect where = boundsOf(path, paint);
  if (shows(where)) m_target.fillPathAndClip(path, rule, paint);
  clipTo(where);
}

void TCanvasPart::onStrokePath(const TCanvasPath &path, const TCanvasPen &pen,
                               const TCanvasPaint &paint) {
  if (shows(boundsOf(path, pen))) m_target.strokePath(path, pen, paint);
}

void TCanvasPart::onDrawMesh(const TCanvasMesh &mesh,
                             const TCanvasPaint &paint) {
  if (shows(boundsOf(mesh, paint))) m_target.drawMesh(mesh, paint);
}

void TCanvasPart::onDrawImage(const TCanvasImage &image,
                              const TCanvasAffine &imageToLocal,
                              const TCanvasImageOptions &options) {
  if (shows(boundsOf(image, imageToLocal)))
    m_target.drawImage(image, imageToLocal, options);
}
