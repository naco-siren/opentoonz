#pragma once

#ifndef TOFFSCREENSURFACE_H
#define TOFFSCREENSURFACE_H

#include "tcommon.h"

#include <memory>

#undef DVAPI
#undef DVVAR
#ifdef TNZCORE_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//! An offscreen surface for the fxs that draw with OpenGL on a render
//! thread (plasticDeformerFx, iwa_FlowPaintBrushFx): made on the main thread
//! when a render starts, carried in TRenderSettings, and made current by the
//! fx with an OpenGL context of its own (step 10c of
//! doc/nexttoonz_core_noqt.md). The core only carries it; what it is belongs
//! to the program's OpenGL side, which installs the factory: tnzglview's
//! TGLView::install() puts in one that makes a QOffscreenSurface, and
//! TGLView::qtSurface() gives it back to the fxs.
class DVAPI TOffscreenSurface {
public:
  typedef std::shared_ptr<TOffscreenSurface> (*Factory)();

  virtual ~TOffscreenSurface();

  //! Makes one with the installed factory, on the main thread (a
  //! QOffscreenSurface must be created there); null when none is installed,
  //! which the fxs treat as a surface that cannot be made current.
  static std::shared_ptr<TOffscreenSurface> create();

  //! Installs the factory (null removes it); once, at start-up.
  static void setFactory(Factory factory);
};

#endif
