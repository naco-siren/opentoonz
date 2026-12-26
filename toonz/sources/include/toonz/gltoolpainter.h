#pragma once

#ifndef GLTOOLPAINTER_H
#define GLTOOLPAINTER_H

// The tools' painter on the desktop's OpenGL viewer (step 7 of
// doc/nexttoonz_phase3_canvas.md).

#include "canvas/tcanvashittester.h"
#include "toonz/viewer/toolpainter.h"

#include <memory>

#undef DVAPI
#undef DVVAR
#ifdef TOONZGLVIEW_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//! Draws in the current OpenGL context, from its modelview matrix, with GLUT's
//! letters. While it lives nothing else may draw or change the matrix; what
//! OpenGL has of state is as before afterwards.
class DVAPI TGlToolPainter {
  struct Imp;
  std::unique_ptr<Imp> m_imp;

public:
  explicit TGlToolPainter(double devPixRatio = 1);
  ~TGlToolPainter();
  TGlToolPainter(const TGlToolPainter &)            = delete;
  TGlToolPainter &operator=(const TGlToolPainter &) = delete;

  TToolPainter &painter();
};

//! Finds the handle under the pointer: the tool's drawing code is run with
//! painter(), and hit() is then the name of the last thing drawn within two
//! and a half device pixels of the pointer, or -1. No OpenGL context is
//! needed. GLUT's letters count by the box around each text.
class DVAPI TToolHitTester {
  struct Imp;
  std::unique_ptr<Imp> m_imp;

public:
  //! \p toDevice is what the drawing starts with, in device pixels from the
  //! bottom left, \p zAxis what a unit of z is there, and \p pointer where
  //! the pointer is.
  TToolHitTester(const TCanvasIRect &deviceBounds, const TAffine &toDevice,
                 const TPointD &zAxis, const TPointD &pointer,
                 double devPixRatio = 1);
  ~TToolHitTester();
  TToolHitTester(const TToolHitTester &)            = delete;
  TToolHitTester &operator=(const TToolHitTester &) = delete;

  TToolPainter &painter();
  int hit() const;
};

#endif  // GLTOOLPAINTER_H
