#pragma once

#ifndef TOONZGLVIEW_H
#define TOONZGLVIEW_H

// toonzglview, the interface's OpenGL drawing of scenes and images (step
// 17.1 of doc/nexttoonz_core_noqt.md): a program that draws with OpenGL
// calls ToonzGlView::install() in main(), after TGLView::install()
// (tglview.h). It gives toonzlib what it drew with OpenGL until 17.1:
// RasterPainter's OpenGL, the whole-frame fallback of
// ToonzScene::renderFrame(), the Plastic deformer's fallback, the vector
// rasterising fallbacks (step 17.1e), TTextureStyle's drawing, and the
// dropping of Plastic textures when images change.

#include "tcommon.h"
#include "traster.h"
#include "tgeometry.h"

class ToonzScene;
class TXsheet;

#undef DVAPI
#undef DVVAR
#ifdef TOONZGLVIEW_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

namespace ToonzGlView {

//! Installs all of it; once, in main() (more calls do nothing more).
DVAPI void install();

//! A camera-stand render of \p xsh in \p placedRect, with the given
//! world-to-placed reference change, over \p ras; OpenGL only, on the
//! current context (Mac, Linux) or an offline one (Windows).
//! ToonzScene::renderFrame() with a placed rectangle until step 17.1d.
DVAPI void renderFrame(const ToonzScene &scene, const TRaster32P &ras, int row,
                       const TXsheet *xsh, const TRectD &placedRect,
                       const TAffine &worldToPlacedAff);

// the parts of install() (toonzglview's own files)
void installStageGl();
void installSceneRenders();
void installTextures();
void installPlasticDeformerFx();
void installVectorRasterizer();
void installStyles();

}  // namespace ToonzGlView

#endif
