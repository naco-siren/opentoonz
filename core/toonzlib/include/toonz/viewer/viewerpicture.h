#pragma once

#ifndef VIEWERPICTURE_H
#define VIEWERPICTURE_H

// A frame of the scene as a viewer shows it, drawn into a raster on the CPU:
// the background, the table and the colour card, the scene's columns, the
// overlays (step 3 of doc/nexttoonz_phase3_canvas.md). Read only: no tools,
// no onion skin, no 3D. The iPad demo shell's viewer; the desktop's draws
// the same parts itself (SceneViewer::paintGL()).

#include "toonz/viewer/vieweroverlay.h"

#include "traster.h"

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class ToonzScene;

namespace ViewerPicture {

struct Options {
  //! From the scene's coordinates to pixels from the centre of the raster,
  //! y up: SceneViewer::getViewMatrix().
  TAffine view;

  bool table      = true;
  bool colorCard  = false;
  bool camera     = true;
  bool safeAreas  = false;
  bool fieldGuide = false;

  TPixel32 background = TPixel32(128, 128, 128);
  TPixel32 tableColor = TPixel32(153, 166, 179);
  std::vector<ViewerOverlay::SafeArea> safeAreaList;
  ViewerOverlay::TextPainter text;  //!< None: no names, no numbers.
};

//! The view that shows the whole of frame \p row's camera in a picture of
//! \p size, \p part of its width or height taken up by it.
DVAPI TAffine fitCamera(ToonzScene *scene, int row, const TDimension &size,
                        double part);

//! Fills \p ras. False, with nothing drawn, in a build that has no
//! rasteriser but OpenGL. What of the scene only OpenGL draws is left out
//! or drawn with it, as ToonzScene::renderFrame() does.
DVAPI bool draw(const TRaster32P &ras, ToonzScene *scene, int row,
                const Options &options);

}  // namespace ViewerPicture

#endif  // VIEWERPICTURE_H
