#pragma once

#ifndef TCANVASPART_H
#define TCANVASPART_H

// Drawing again only what has changed (section 8.5 of
// doc/nexttoonz_phase3_canvas.md): a canvas that notes what is drawn, to be
// compared with what was drawn the last time, and one that lets through what
// touches a part of the picture.

#include "canvas/tcanvas.h"

#include <cstdint>

//! The smallest rectangle around both; an empty one adds nothing.
TNZCANVAS_API TCanvasIRect uniteRects(const TCanvasIRect &a,
                                      const TCanvasIRect &b);
TNZCANVAS_API TCanvasIRect intersectRects(const TCanvasIRect &a,
                                          const TCanvasIRect &b);

//! A number that stands for \p size bytes, going on from \p seed. Not for
//! anything an attacker has a say in, nor to be kept: another build may
//! work it out differently.
TNZCANVAS_API std::uint64_t canvasHash(const void *data, std::size_t size,
                                       std::uint64_t seed = 0);

//! What the two have in common: for each call the pixels it can touch.
/*!
  The rectangles are never too small, whatever the backend does with smooth
  edges, corners and grown shapes; they are often larger than what is drawn.
*/
class TNZCANVAS_API TCanvasBoundsKeeper : public TCanvas {
public:
  TCanvasIRect deviceBounds() const final { return m_device; }

protected:
  TCanvasBoundsKeeper(const TCanvasIRect &device, const TCanvasAffine &base);

  //! Where drawing can still show: inside what it has been clipped to.
  const TCanvasIRect &clip() const { return m_clips.back(); }
  void clipTo(const TCanvasIRect &rect);

  // Before clipping
  TCanvasIRect boundsOf(const std::vector<TCanvasPoint> &points,
                        double margin) const;
  TCanvasIRect boundsOf(const TCanvasPath &path,
                        const TCanvasPaint &paint) const;
  TCanvasIRect boundsOf(const TCanvasPath &path, const TCanvasPen &pen) const;
  //! How far from the path that is, in pixels.
  double marginOf(const TCanvasPen &pen) const;
  TCanvasIRect boundsOf(const TCanvasMesh &mesh,
                        const TCanvasPaint &paint) const;
  TCanvasIRect boundsOf(const TCanvasImage &image,
                        const TCanvasAffine &imageToLocal) const;

  // To be called by those of the classes below
  void onSave() override;
  void onRestore() override;

private:
  TCanvasIRect m_device;
  std::vector<TCanvasIRect> m_clips;
};

//-----------------------------------------------------------------------------

//! Draws nothing, and notes for every call a number and the pixels it can
//! touch.
/*!
  Two calls with the same number draw the same: everything goes into it that
  the call says, the transform and the clip it is made in, and the pixels of
  its images. So where the calls of two drawings are the same, one after the
  other, the drawings are, and where they are not is where to draw again.
  Calls that cannot touch any pixel are left out.
*/
class TNZCANVAS_API TCanvasTrace final : public TCanvasBoundsKeeper {
public:
  struct Call {
    std::uint64_t what;
    TCanvasIRect where;
  };
  typedef std::vector<Call> Calls;

  explicit TCanvasTrace(const TCanvasIRect &device,
                        const TCanvasAffine &base = TCanvasAffine());

  const Calls &calls() const { return m_calls; }
  Calls takeCalls() { return std::move(m_calls); }

  //! Where a drawing of \p a and one of \p b can differ.
  static TCanvasIRect difference(const Calls &a, const Calls &b);
  //! Everything they can touch.
  static TCanvasIRect bounds(const Calls &calls);

protected:
  void onSave() override;
  void onRestore() override;
  void onConcat(const TCanvasAffine &) override {}
  void onClipPath(const TCanvasPath &path, TCanvasFillRule rule,
                  TCanvasClipOp op, bool antialias) override;
  void onClipMesh(const TCanvasMesh &mesh, TCanvasClipOp op) override;
  void onFillPath(const TCanvasPath &path, TCanvasFillRule rule,
                  const TCanvasPaint &paint) override;
  void onFillPathAndClip(const TCanvasPath &path, TCanvasFillRule rule,
                         const TCanvasPaint &paint) override;
  void onStrokePath(const TCanvasPath &path, const TCanvasPen &pen,
                    const TCanvasPaint &paint) override;
  void onDrawMesh(const TCanvasMesh &mesh, const TCanvasPaint &paint) override;
  void onDrawImage(const TCanvasImage &image, const TCanvasAffine &imageToLocal,
                   const TCanvasImageOptions &options) override;

private:
  Calls m_calls;
  std::vector<std::uint64_t> m_clipHashes;

  //! For what comes next: the kind of the call and the transform.
  std::uint64_t begin(int kind) const;
  void add(std::uint64_t what, const TCanvasIRect &where);
};

//-----------------------------------------------------------------------------

//! Hands on to another canvas what can touch the pixels in a rectangle, and
//! nothing else.
/*!
  Those pixels end up exactly as if everything had been handed on. The
  others do not: a shape that reaches into the rectangle is drawn whole, for
  a shape that is cut off is not always rounded the same. So the picture
  drawn on is one to copy the rectangle from.
*/
class TNZCANVAS_API TCanvasPart final : public TCanvasBoundsKeeper {
public:
  TCanvasPart(TCanvas &target, const TCanvasIRect &only);
  ~TCanvasPart() override;

  //! What may have been drawn on, in the rectangle or out of it.
  const TCanvasIRect &touched() const { return m_touched; }

  double pixelSize() const override { return m_target.pixelSize(); }

protected:
  void onSave() override;
  void onRestore() override;
  void onConcat(const TCanvasAffine &aff) override;
  void onPushId(int id) override { m_target.pushId(id); }
  void onPopId() override { m_target.popId(); }
  void onClipPath(const TCanvasPath &path, TCanvasFillRule rule,
                  TCanvasClipOp op, bool antialias) override;
  void onClipMesh(const TCanvasMesh &mesh, TCanvasClipOp op) override;
  void onFillPath(const TCanvasPath &path, TCanvasFillRule rule,
                  const TCanvasPaint &paint) override;
  void onFillPathAndClip(const TCanvasPath &path, TCanvasFillRule rule,
                         const TCanvasPaint &paint) override;
  void onStrokePath(const TCanvasPath &path, const TCanvasPen &pen,
                    const TCanvasPaint &paint) override;
  void onDrawMesh(const TCanvasMesh &mesh, const TCanvasPaint &paint) override;
  void onDrawImage(const TCanvasImage &image, const TCanvasAffine &imageToLocal,
                   const TCanvasImageOptions &options) override;

private:
  TCanvas &m_target;
  TCanvasIRect m_only, m_touched;
  int m_saved = 0;  //!< On the target, by this canvas.

  //! Whether to draw what covers \p where, which is then noted.
  bool shows(const TCanvasIRect &where);
};

#endif  // TCANVASPART_H
