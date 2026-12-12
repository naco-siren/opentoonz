#pragma once

#ifndef VECTORRASTERIZERGL_H
#define VECTORRASTERIZERGL_H

// toonzlib's OpenGL fallbacks for putting vector drawings on rasters (step
// 17.1e of doc/nexttoonz_core_noqt.md, decision Q17.1-B): what
// ToonzImageUtils, TRasterImageUtils, TLevelColumnFx and ImageRasterizer drew
// through an offscreen OpenGL context when the CPU rasteriser could not
// (TVectorRasterizer). The interface's OpenGL library (toonzglview)
// implements it with that code and installs it (ToonzGlView::install());
// without it those draw nothing there and say so (toonz/withoutopengl.h).

#include "tcommon.h"
#include "traster.h"
#include "trasterimage.h"

#include <memory>

class TStroke;
class TRegion;
class TPalette;
class TVectorImage;
class TVectorRenderData;

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class DVAPI VectorRasterizerGl {
public:
  virtual ~VectorRasterizerGl() {}

  // ToonzImageUtils (toonzimageutils.cpp)
  //! \p stroke drawn as \p rd says on a white raster of \p size.
  virtual TRaster32P strokeOnWhite(const TDimension &size,
                                   const TVectorRenderData &rd,
                                   TStroke *stroke) const = 0;
  //! \p filled if given (an image made of the stroke, filled), else
  //! \p stroke, on white.
  virtual TRaster32P strokeOrFillOnWhite(const TDimension &size,
                                         const TVectorRenderData &rd,
                                         TStroke *stroke,
                                         TVectorImage *filled) const = 0;
  //! \p region on white, with the alpha test.
  virtual TRaster32P regionOnWhite(const TDimension &size,
                                   const TVectorRenderData &rd,
                                   TRegion *region) const = 0;

  // TRasterImageUtils (trasterimageutils.cpp)
  //! The whole stroke in its own colours on transparent pixels, in \p rect
  //! (its box enlarged by a pixel); a null raster when its style draws
  //! nothing.
  virtual TRaster32P wholeStroke(const TRect &rect, TStroke *stroke,
                                 TPalette *palette,
                                 bool doAntialias) const = 0;
  //! \p region on transparent pixels, with the alpha test.
  virtual TRaster32P regionOnTransparent(const TDimension &size,
                                         const TVectorRenderData &rd,
                                         TRegion *region) const = 0;

  // TLevelColumnFx (tcolumnfx.cpp)
  //! \p vi drawn as \p rd says into \p out, through an offscreen context of
  //! at least \p size that \p context keeps from frame to frame (the fx's).
  virtual void levelColumnFrame(std::shared_ptr<void> &context,
                                const TDimension &size, TVectorImage *vi,
                                const TVectorRenderData &rd,
                                const TRasterP &out) const = 0;

  // ImageRasterizer (imagebuilders.cpp)
  //! \p vi, of pixel box \p bbox (size \p d), as a raster image placed as
  //! the CPU path places it.
  virtual TRasterImageP rasterizerFrame(const TDimension &d,
                                        const TVectorRenderData &rd,
                                        TVectorImage *vi,
                                        const TRectD &bbox) const = 0;

  // The particle fxs' default shape (stdfx's particlesfx.cpp and
  // iwa_particlesfx.cpp, since step 19e), a converted vector level's frames
  // (the engine's ntconvertjob.cpp, since step 19h)
  //! \p vi drawn as \p rd says on transparent pixels of \p size.
  virtual TRaster32P wholeImage(const TDimension& size,
                                const TVectorRenderData& rd,
                                TVectorImage* vi) const = 0;
};

//! Sets it, returning the one it replaces (nullptr: none).
DVAPI const VectorRasterizerGl *setVectorRasterizerGl(
    const VectorRasterizerGl *gl);
DVAPI const VectorRasterizerGl *vectorRasterizerGl();

#endif
