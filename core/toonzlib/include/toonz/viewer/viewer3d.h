#pragma once

#ifndef VIEWER3D_H
#define VIEWER3D_H

// The viewer's 3D view: the scene's planes one behind the other, seen from
// the side (step 5 of doc/nexttoonz_phase3_canvas.md). It has no
// perspective, so every plane lands on the screen by an affine transform of
// its own, and nothing of it needs a canvas with a third dimension.
//
// Like vieweroverlay.h: everything is an argument, no application, no
// OpenGL.

#include "canvas/tcanvas.h"
#include "tgeometry.h"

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

namespace Viewer3D {

//! From where the scene is looked at. Angles are in degrees.
struct DVAPI Look {
  TPointD pan;       //!< In pixels.
  double zoom  = 1;
  double phi   = 0;  //!< About the vertical axis, -90 to 90.
  double theta = 0;  //!< About the horizontal one: 0 level, 90 from above.

  //! Where a point is seen, in pixels from the centre of the viewer, y up.
  TPointD project(const T3DPointD &p) const;
  //! The same for the points of a plane.
  TAffine plane(double z) const;
};

//! What shows where a layer is: its rectangle, and lines to its shadows on
//! the floor and on the wall. All in the layer's plane: \p canvas has to be
//! in its coordinates (Look::plane()).
DVAPI void drawLayerShadow(TCanvas &canvas, const TRectD &layer, double phi);

//! What the camera sees: its frame at the depths \p planes and the lines
//! that join them, and the same on the floor and the wall. \p corners are
//! those of its rectangle on the table, from the bottom left one round.
//! \p canvas is in the look's pixels.
DVAPI void drawCamera(TCanvas &canvas, const Look &look,
                      const TPointD corners[4], double cameraZ,
                      std::vector<double> planes, bool reference);

//! The floor and the wall, from \p minZ to the front. For the shells
//! without OpenGL: the desktop's viewer lets the depth buffer say which of
//! two lines is in front, here it is the one drawn later. The two differ
//! only where the floor or the wall is seen almost from its edge.
DVAPI void drawBox(TCanvas &canvas, const Look &look, double minZ);

}  // namespace Viewer3D

#endif  // VIEWER3D_H
