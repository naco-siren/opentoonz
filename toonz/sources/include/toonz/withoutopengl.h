#pragma once

#ifndef WITHOUTOPENGL_H
#define WITHOUTOPENGL_H

// What a program without OpenGL (the iPad's, the build without Qt) leaves
// out of what it draws (step 17.1d of doc/nexttoonz_core_noqt.md, decision
// Q17.1-C). The desktop has OpenGL (toonzglview installed) and draws all of
// it as before; without it, toonzlib draws on the CPU what it can, leaves
// the rest out and says so with reportWarning(), once per reason in each
// render.

#include "tcommon.h"

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

namespace WithoutOpenGl {

//! What was left out (bits; Stage::RasterPainter::missing() is a set of
//! the first ones).
enum What : int {
  Nothing       = 0,
  Plastic       = 1 << 0,   //!< a Plastic deformation (in a scene's image)
  Mesh          = 1 << 1,   //!< a mesh's wireframe, stacking order, rigidity
  Mask          = 1 << 2,   //!< a mask (TAB Pro's)
  ColorMask     = 1 << 3,   //!< the colour channels' mask
  GuidedDrawing = 1 << 4,   //!< the guided drawing's strokes
  VectorStyle   = 1 << 5,   //!< a vector style the CPU does not draw
  Autoclose     = 1 << 6,   //!< the autoclose gaps (the ink check)
  NoContext     = 1 << 7,   //!< everything: no raster and no OpenGL
  PlasticFx     = 1 << 8,   //!< a Plastic deformer fx's output
  VectorLevel   = 1 << 9,   //!< a vector level's frame in a render
  ToolStroke    = 1 << 10,  //!< a stroke a tool adds to a raster image
  ParticleShape = 1 << 11   //!< a particle fx's default shape (step 19e)
};

//! Says what \p what (a set of What) left out, once each reason.
DVAPI void report(int what);

//! The same, once per reason in each render of TRenderer (renderId()), for
//! what fx computations leave out.
DVAPI void reportInRender(int what);

}  // namespace WithoutOpenGl

#endif
