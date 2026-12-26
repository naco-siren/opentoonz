#pragma once

#ifndef IMAGEPICTURE_H
#define IMAGEPICTURE_H

// One image as a window shows it: the flipbook's frame and a render's in the
// viewer, with their backgrounds, channels and comparison, and the plane on
// which the popups show their samples (step 8 of
// doc/nexttoonz_phase3_canvas.md). Nothing here knows OpenGL: what is drawn
// goes to a Surface, which is a raster or, on the desktop, an OpenGL window
// (toonz/imagepaintergl.h).

#include "toonz/imagepainter.h"

#include "canvas/tcanvas.h"
#include "tgeometry.h"
#include "traster.h"

#include <functional>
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

class TMeshImage;
class TVectorImage;
class TVectorRenderData;

namespace Stage {
class RasterPainter;
}
namespace ViewerOverlay {
struct SafeArea;
}

namespace ImagePicture {

//! Where a picture is put together. Positions are pixels from the bottom
//! left corner.
class DVAPI Surface {
public:
  virtual ~Surface() {}

  virtual TDimension getSize() const = 0;

  virtual void clear(const TCanvasColor &color) = 0;

  struct Put {
    TPoint pos;                   //!< Of the bottom left pixel.
    const TRect *clip = nullptr;  //!< Only here.
    int channels      = 0;  //!< Only these (TRop::RChan, ...) and the alpha;
                            //!< 0: all.
    bool over = false;      //!< Blended, as premultiplied; or instead of what
                            //!< is there.
  };
  //! \p ras has 8 or 16 bits a channel, or floats, and is shown with as
  //! many as the surface can.
  virtual void putRaster(const TRasterP &ras, const Put &put) = 0;

  //! \p image as \p rd says, whose coordinates \p place takes to pixels.
  virtual void drawVectorImage(const TAffine &place,
                               const TVectorRenderData &rd,
                               const TVectorImage *image) = 0;

  //! Calls \p draw with a canvas whose unit is a pixel.
  virtual void drawOnCanvas(const std::function<void(TCanvas &)> &draw) = 0;

  //! Calls \p draw with a painter for a frame of a scene (Stage::visit()),
  //! \p view from the scene's coordinates to pixels from the centre.
  virtual void drawStage(
      const TAffine &view, const ImagePainter::VisualSettings &settings,
      const std::function<void(Stage::RasterPainter &)> &draw) = 0;
};

//! On the CPU, into a raster.
class DVAPI RasterSurface final : public Surface {
  TRaster32P m_ras;
  bool m_failed = false;

public:
  explicit RasterSurface(const TRaster32P &ras) : m_ras(ras) {}

  //! Something was left out: the build has no rasteriser, or a vector image
  //! has a style that only OpenGL draws.
  bool hasFailed() const { return m_failed; }

  TDimension getSize() const override { return m_ras->getSize(); }
  void clear(const TCanvasColor &color) override;
  void putRaster(const TRasterP &ras, const Put &put) override;
  void drawVectorImage(const TAffine &place, const TVectorRenderData &rd,
                       const TVectorImage *image) override;
  void drawOnCanvas(const std::function<void(TCanvas &)> &draw) override;
  void drawStage(
      const TAffine &view, const ImagePainter::VisualSettings &settings,
      const std::function<void(Stage::RasterPainter &)> &draw) override;
};

//-----------------------------------------------------------------------------
// A frame of the flipbook, or a render over the viewer.

//! Draws \p image about the surface's centre, \p view from there.
/*!
  \p imageSize is the whole frame's when \p image is a part of it (0: it is
  not), and \p loadbox which part of the image to compare with. With
  VisualSettings::m_blankColor set there is a rectangle of that colour
  instead of the image.
*/
DVAPI void drawImage(Surface &surface, const TImageP &image,
                     const TDimension &imageSize, const TAffine &view,
                     const ImagePainter::VisualSettings &visualSettings,
                     const ImagePainter::CompareSettings &compareSettings,
                     const TRect &loadbox = TRect());

//! The two red frames of a picture that is out of date: its effect has
//! changed and the new one is not rendered yet.
DVAPI void drawPendingFrames(TCanvas &canvas, const TDimension &size);

//! \p box, where the image is, in red dashes, and the safe areas in it.
DVAPI void drawSafeAreas(TCanvas &canvas, const TRectD &box,
                         const std::vector<ViewerOverlay::SafeArea> &areas);

enum class Selection {
  Zoom,     //!< what to zoom to: red
  Loadbox,  //!< the part of the frames to load: blue
  Pick      //!< the colour picker's: red dashes, open where the pointer is
};
//! From where the drag started to where it is, in pixels from the centre of
//! a surface of \p size.
DVAPI void drawSelection(TCanvas &canvas, const TDimension &size,
                         const TPoint &from, const TPoint &to, Selection what);

//-----------------------------------------------------------------------------
// The plane of the popups' samples. \p view is from its coordinates, the
// scene's (Stage::inch to an inch), to pixels.

struct Plane {
  TAffine view;
  TCanvasColor colors[2];  //!< Two that are not the same: a chessboard's.
  double chessSize = 40;   //!< The side of one of its squares.
};
DVAPI void drawPlane(Surface &surface, const Plane &plane);

//! \p image about the origin of the plane, over what is there. Without a
//! resolution of its own it has Stage::inch dots to an inch.
DVAPI void drawImageOnPlane(Surface &surface, const TImageP &image,
                            const TAffine &view);

//! The edges of a mesh, in a translucent green.
DVAPI void drawMeshOnPlane(Surface &surface, const TMeshImage &mesh,
                           const TAffine &view);

//! The centre lines of the strokes, in red.
DVAPI void drawCenterlinesOnPlane(Surface &surface, const TVectorImage &image,
                                  const TAffine &view);

//! A thick red frame: what is shown is being worked out anew.
DVAPI void drawWorkingFrame(TCanvas &canvas, const TDimension &size);

}  // namespace ImagePicture

#endif  // IMAGEPICTURE_H
