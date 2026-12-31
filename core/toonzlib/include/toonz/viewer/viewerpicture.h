#pragma once

#ifndef VIEWERPICTURE_H
#define VIEWERPICTURE_H

// A frame of the scene as a viewer shows it, drawn into a raster on the CPU:
// the background, the table and the colour card, the scene's columns, the
// overlays (step 3 of doc/nexttoonz_phase3_canvas.md); or the 3D view of it
// (step 5). Read only: no tools. The iPad demo shell's viewer; the desktop's
// draws the same parts itself (SceneViewer::paintGL()).

#include "toonz/onionskinmask.h"
#include "toonz/viewer/viewer3d.h"
#include "toonz/viewer/vieweroverlay.h"

#include "timage.h"
#include "traster.h"

#include <cstddef>
#include <functional>
#include <memory>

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
  //! For draw(): with \p isPart, \p origin is where the view's (0, 0)
  //! is in the raster, counted from its bottom left corner.
  bool isPart = false;
  TPointD origin;

  //! The current column, if one is worked on: its drawing gets its regions
  //! as it is first shown, which rounds its strokes, and only it is under
  //! the ToonzCheck's checks.
  int column = -1;

  //! The other frames that shine through.
  OnionSkinMask onionSkin;
  //! One frame of many: no drawing gets its regions for it.
  bool isPlaying = false;

  bool table      = true;
  bool colorCard  = false;
  bool camera     = true;
  bool safeAreas  = false;
  bool fieldGuide = false;

  TPixel32 background = TPixel32(128, 128, 128);
  TPixel32 tableColor = TPixel32(153, 166, 179);
  std::vector<ViewerOverlay::SafeArea> safeAreaList;
  ViewerOverlay::TextPainter text;  //!< None: no names, no numbers.

  //! The columns' planes one behind the other, seen as \p look says instead
  //! of \p view. Around the scene there is then only the
  //! camera and the colour card.
  bool in3d = false;
  Viewer3D::Look look;

  bool meshes = true;  //!< The wires of the Plastic meshes.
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

//-----------------------------------------------------------------------------

//! Where a drawing can be other than the last time.
struct Changes {
  //! Neither: anywhere, in any image, palette or placement. An image: in no
  //! other. Whether something was placed differently is always looked at.
  const TImage *image = nullptr;
  //! In the colours of this palette and nothing else: the images that have it
  //! now, whichever and wherever they are, are drawn differently.
  const TPalette *palette = nullptr;
  //! Of the image, in the scene's coordinates, as it is in the current column
  //! (Options::column); empty: anywhere. What
  //! TTool::Viewer::invalidateRect() is given.
  TRectD where;
};

//! The picture draw() makes with a tool's drawing on it, for a viewer that
//! is drawn again and again (section 8.5 of doc/nexttoonz_phase3_canvas.md).
/*!
  Every time it looks for what is different from the last time - in the
  calls that draw the vector images and what is around the scene, in the
  pixels of the rasters - and draws only that part of the picture again. The
  pixels are always those that drawing all of it would give.

  When a large part of the picture changes, it also keeps what the columns
  below the change look like together, and the rasters above it as they are
  at this size. A column that has not changed is then not drawn again. (A
  vector image above the change is, where the change is.)

  It keeps five rasters of the picture's size, and up to six more while large
  parts change. The 3D view and what only OpenGL draws are drawn whole.
*/
class DVAPI Kept {
public:
  //! Draws in pixels from the centre of the picture, y up, as Options::view.
  typedef std::function<void(TCanvas &)> Paint;

  Kept();
  ~Kept();
  Kept(const Kept &)            = delete;
  Kept &operator=(const Kept &) = delete;

  //! False as for draw() above.
  bool draw(const TDimension &size, ToonzScene *scene, int row,
            const Options &options, const Changes &changes = Changes(),
            const Paint &tool = Paint());

  //! The same raster until the size is another. Not to be drawn on.
  const TRaster32P &picture() const;
  //! The pixels of it that the last draw() may have changed.
  TRect changed() const;

  //! How many bytes the pictures it keeps may take. Not less than three or
  //! four of the view's size, which it cannot do without; with more it also
  //! keeps what is below and above the column that is worked on.
  void setMemoryLimit(std::size_t bytes);
  //! How many they take now.
  std::size_t memory() const;

  //! Gives the memory back.
  void clear();

private:
  struct Imp;
  std::unique_ptr<Imp> m_imp;
};

}  // namespace ViewerPicture

#endif  // VIEWERPICTURE_H
