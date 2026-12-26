#pragma once

#ifndef VIEWEROVERLAY_H
#define VIEWEROVERLAY_H

// What a viewer draws under and over the scene: the table, the colour card,
// the camera's box, the safe areas, the guides, the field guide (step 2 of
// doc/nexttoonz_phase3_canvas.md). Drawn on a canvas, with everything that is
// drawn given as an argument: nothing here knows an application, preferences
// or OpenGL. The desktop viewer reads its arguments from TApp
// (toonz/viewerdraw.cpp), another shell from its own document.
//
// Coordinates are those of the canvas when the function is called: the
// caller concatenates the camera's (or the table's) placement first. Lines
// are one device pixel wide and not smoothed.

#include "canvas/tcanvas.h"
#include "tgeometry.h"
#include "tpixel.h"

#include <functional>
#include <string>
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

namespace TTextService {
class Service;
}

namespace ViewerOverlay {

//! Draws \p text with its base line starting at \p pos, \p scale times its
//! usual size, in the canvas's current coordinates. The canvas has no text
//! of its own (question Q2 of the design), so whoever calls gives this; with
//! none, no text is drawn.
typedef std::function<void(TCanvas &canvas, const TPointD &pos, double scale,
                           const std::string &text, const TCanvasColor &color)>
    TextPainter;

//! Text (UTF-8) by \p service, in \p family or, if that is empty, in the
//! service's own font; about as large as the old viewer's. For the shells
//! without OpenGL. \p service is kept, not copied.
DVAPI TextPainter textBy(TTextService::Service &service,
                         const std::wstring &family = std::wstring());

//! The table: a disc with the peg bar's side cut off.
DVAPI void drawTable(TCanvas &canvas, const TPixel32 &tableColor,
                     const TPixel32 &backgroundColor);

//! The camera's rectangle filled with the scene's background colour.
DVAPI void drawColorCard(TCanvas &canvas, const TRectD &camera,
                         const TPixel32 &color);

enum class CameraLine {
  Dashed,    //!< red
  Reference  //!< looking through the camera: magenta, nearly solid
};

//! The camera's border and the cross at its centre. \p pixelSize is by how
//! much the right and the top side are drawn inside the rectangle.
DVAPI void drawCameraBox(TCanvas &canvas, const TRectD &camera,
                         double pixelSize, CameraLine line);
//! Its name, above the top left corner.
DVAPI void drawCameraName(TCanvas &canvas, const TRectD &camera,
                          const std::string &name, CameraLine line,
                          const TextPainter &text);
//! The part of the camera a preview is limited to.
DVAPI void drawSubCamera(TCanvas &canvas, const TRectD &rect,
                         double pixelSize);

struct SafeArea {
  double width, height;  //!< In percent of the camera's.
  TPixel32 color;
};
//! Around the origin, which is the camera's centre.
DVAPI void drawSafeAreas(TCanvas &canvas, const TRectD &camera,
                         const std::vector<SafeArea> &areas);

//! A rectangle such as the 4:3 centre cut (toonz/cameraguide.h). An empty
//! one is not drawn.
DVAPI void drawCameraGuide(TCanvas &canvas, const TRectD &rect);

//! Everything of \p deviceRect (in device pixels) outside of the camera.
DVAPI void drawCameraMask(TCanvas &canvas, const TRectD &deviceRect,
                          const TRectD &camera, const TPixel32 &color);

struct Guides {
  std::vector<double> xs;  //!< Where the vertical lines are.
  std::vector<double> ys;  //!< Where the horizontal ones are.
};
//! \p visible is what the lines have to cross; they are drawn a little
//! longer, up to a line of a grid that suits \p scale, so that their dashes
//! stay where they are while the view is moved by less than that.
DVAPI void drawGuides(TCanvas &canvas, const TRectD &visible, double scale,
                      const Guides &guides);

//! \p size fields (at least 4) on either side of the centre.
DVAPI void drawFieldGuide(TCanvas &canvas, int size, double aspectRatio,
                          const TextPainter &text);

//! What is behind a drawing that is edited on its own, in place of the
//! table and the colour card.
DVAPI void drawLevelBox(TCanvas &canvas, const TRectD &box,
                        const TPixel32 &color);

//! Around the camera while its preview is not up to date.
DVAPI void drawPreviewPending(TCanvas &canvas, const TRectD &camera);

struct MotionPath {
  std::vector<TPointD> line;    //!< The curve, cut into straight pieces.
  std::vector<TPointD> points;  //!< Its control points: numbered from 0.
  bool selected  = false;       //!< Being edited itself, not its object.
  bool hasCentre = false;
  TAffine centre;  //!< Takes the origin to where the object's centre is.
  double centreRadius = 5;  //!< In pixels of the canvas.
};
//! The path an object moves along, in the coordinates of the path.
DVAPI void drawMotionPath(TCanvas &canvas, const MotionPath &path,
                          const TextPainter &text);

//! The cross at the centre of a locator, around the origin.
DVAPI void drawLocatorCross(TCanvas &canvas);

//! Lines of red text, one under the other, the first with its base line
//! starting at \p topLeft, \p scale times the usual size.
DVAPI void drawStatus(TCanvas &canvas, const TPointD &topLeft, double scale,
                      const std::vector<std::string> &lines,
                      const TextPainter &text);

}  // namespace ViewerOverlay

#endif  // VIEWEROVERLAY_H
