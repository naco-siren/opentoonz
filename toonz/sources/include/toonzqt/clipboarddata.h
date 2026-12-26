#pragma once

#ifndef CLIPBOARDDATA_H
#define CLIPBOARDDATA_H

// The core's clipboard data (toonz/tclipboard.h: strokes, pieces of
// drawings...) in the system's clipboard, through Qt.

#include "toonzqt/dvmimedata.h"
#include "toonz/tclipboard.h"
#include "toonz/strokesdata.h"
#include "toonz/rasterimagedata.h"

#include <memory>

#undef DVAPI
#undef DVVAR
#ifdef TOONZQT_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//! A piece of data of the core, as Qt's clipboard takes it.
class DVAPI ClipboardMimeData final : public DvMimeData {
  std::unique_ptr<TClipboardData> m_data;

public:
  explicit ClipboardMimeData(std::unique_ptr<TClipboardData> data);
  ~ClipboardMimeData();

  const TClipboardData *getData() const { return m_data.get(); }
  ClipboardMimeData *clone() const override;

  //! Adds what other programs and another run of this one understand: an
  //! image, and strokes or drawings in formats of our own.
  void setTransferFormats();
};

//! The data of a kind in \p mime, if it is that: what dynamic_cast did when
//! the data were QMimeData themselves.
template <class T>
const T *clipboardData(const QMimeData *mime) {
  const ClipboardMimeData *data = dynamic_cast<const ClipboardMimeData *>(mime);
  return data ? dynamic_cast<const T *>(data->getData()) : nullptr;
}

//! What another run of the program has copied; nullptr if there is none.
DVAPI std::unique_ptr<StrokesData> transferredStrokes(const QMimeData *mime);
DVAPI std::unique_ptr<RasterImageData> transferredDrawing(
    const QMimeData *mime);

#endif
