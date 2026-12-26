#pragma once

#ifndef TCANVASHITTESTER_H
#define TCANVASHITTESTER_H

#include "canvas/tcanvas.h"

//! A canvas that draws nothing and finds out what is under the pointer: the
//! code that draws is run on it, and hit() is then the name (pushId()) of
//! the last thing drawn that touches a small rectangle of the device.
/*!
  The rules are those of OpenGL's selection mode, which the tools were
  written for (GL_SELECT with gluPickMatrix):

  - what is drawn later wins;
  - what has several names goes by the first, the one pushed outermost;
    what has none is never found;
  - a line counts by its middle, whatever its width, and is whole whatever
    its dashes; a dot of a pen in device units by its centre; a dot of a pen
    in local units, a fill, a mesh and an image by what they cover;
  - clips do not matter, nor does the colour, unless it is wholly
    transparent: a canvas is not asked to draw that.
*/
class TNZCANVAS_API TCanvasHitTester final : public TCanvas {
public:
  //! Looks at the square of \p size device pixels around \p center.
  //! \p baseToDevice is what drawing starts with, in the coordinates of
  //! \p center.
  TCanvasHitTester(const TCanvasIRect &deviceBounds,
                   const TCanvasAffine &baseToDevice,
                   const TCanvasPoint &center, double size);

  //! Nothing found yet: -1.
  int hit() const { return m_hit; }

  TCanvasIRect deviceBounds() const override { return m_bounds; }

protected:
  void onSave() override {}
  void onRestore() override {}
  void onConcat(const TCanvasAffine &) override {}
  void onPushId(int id) override { m_ids.push_back(id); }
  void onPopId() override {
    if (!m_ids.empty()) m_ids.pop_back();
  }
  void onClipPath(const TCanvasPath &, TCanvasFillRule, TCanvasClipOp,
                  bool) override {}
  void onClipMesh(const TCanvasMesh &, TCanvasClipOp) override {}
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
  TCanvasIRect m_bounds;
  double m_x0, m_y0, m_x1, m_y1;
  std::vector<int> m_ids;
  int m_hit = -1;

  bool contains(const TCanvasPoint &p) const;
  bool touchesSegment(const TCanvasPoint &a, const TCanvasPoint &b) const;
  bool touchesPolygon(const TCanvasPoint *points, std::size_t count) const;
};

#endif  // TCANVASHITTESTER_H
