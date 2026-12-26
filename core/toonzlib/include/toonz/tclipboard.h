#pragma once

#ifndef TCLIPBOARD_H
#define TCLIPBOARD_H

#include "traster.h"
#include "tcommon.h"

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

class StrokesData;
class RasterImageData;

//! What the program itself puts in the clipboard: strokes, a piece of a
//! drawing, hooks, a skeleton...
class DVAPI TClipboardData {
public:
  virtual ~TClipboardData();
  virtual TClipboardData *clone() const = 0;
};

//-----------------------------------------------------------------------------

//! The clipboard as the tools use it. The interface installs its own, which
//! is the system's; without one, what is put here can be taken only here.
class DVAPI TClipboard {
public:
  virtual ~TClipboard() {}

  //! What this program has put there and is still there, or nullptr; good
  //! until something else is put.
  virtual const TClipboardData *data() const = 0;

  //! Puts \p data, and with it, if it has any, the forms other programs (and
  //! another run of this one) understand.
  virtual void setData(std::unique_ptr<TClipboardData> data) = 0;

  //! What another run of this program has put there: strokes, a piece of a
  //! raster drawing; nullptr if there is none.
  virtual std::unique_ptr<StrokesData> transferredStrokes() const     = 0;
  virtual std::unique_ptr<RasterImageData> transferredDrawing() const = 0;

  //! The image there, whoever has put it, or null.
  virtual TRasterP image() const = 0;

  static TClipboard *instance();
  //! \p clipboard must live as long as the program; nullptr: the default.
  static void install(TClipboard *clipboard);
};

#endif
