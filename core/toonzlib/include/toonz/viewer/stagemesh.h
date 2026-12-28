#pragma once

#ifndef STAGEMESH_H
#define STAGEMESH_H

// The meshes of a scene on a canvas: what the viewer shows of a mesh level,
// and a column's image deformed by one (step 5 of
// doc/nexttoonz_phase3_canvas.md). No OpenGL.

#include "canvas/tcanvas.h"

#include "toonz/imagepainter.h"
#include "toonz/stageplayer.h"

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
class TStageObject;
namespace Stage {
class RasterCopies;
}

namespace StageMesh {

//! A mesh image's wireframe, stacking order and rigidity, as the visual
//! settings say. \p viewAff is from the scene's coordinates to the canvas's.
DVAPI void draw(TCanvas &canvas, TMeshImage *mi, const Stage::Player &player,
                const ImagePainter::VisualSettings &vs, const TAffine &viewAff);

//! The image of \p player on the mesh of \p obj's parent, deformed. (\p obj:
//! see Stage::plasticDeformedObject().) The desktop's viewer draws this with
//! OpenGL, from textures it keeps; here the image is drawn on the CPU, at the
//! size it is seen, and kept in \p textures if there are any, in the
//! \p textureSet (RasterPainter::setTextures()). False: there was no room.
DVAPI bool drawDeformed(TCanvas &canvas, TStageObject *obj,
                        const Stage::Player &player, const TAffine &viewAff,
                        Stage::RasterCopies *textures = nullptr,
                        int textureSet                = 0);

}  // namespace StageMesh

#endif  // STAGEMESH_H
