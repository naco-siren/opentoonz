#pragma once

#ifndef IMAGEPAINTERGL_H
#define IMAGEPAINTERGL_H

// The desktop's OpenGL windows as something ImagePicture draws on
// (toonz/viewer/imagepicture.h): the flipbook, the preview in the viewer, the
// popups' samples.

#include "toonz/viewer/imagepicture.h"

#undef DVAPI
#undef DVVAR
#ifdef TOONZGLVIEW_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//! The current OpenGL context, whose projection maps a unit to a pixel. The
//! modelview matrix is not looked at, and is as before afterwards.
class DVAPI TGlImageSurface final : public ImagePicture::Surface {
  TDimension m_size;
  TPointD m_vectorOffset;

public:
  //! Vector images are drawn \p vectorOffset pixels off: the flipbook's
  //! always were.
  explicit TGlImageSurface(const TDimension &size,
                           const TPointD &vectorOffset = TPointD())
      : m_size(size), m_vectorOffset(vectorOffset) {}

  TDimension getSize() const override { return m_size; }
  void clear(const TCanvasColor &color) override;
  void putRaster(const TRasterP &ras, const Put &put) override;
  void drawVectorImage(const TAffine &place, const TVectorRenderData &rd,
                       const TVectorImage *image) override;
  void drawOnCanvas(const std::function<void(TCanvas &)> &draw) override;
  void drawStage(
      const TAffine &view, const ImagePainter::VisualSettings &settings,
      const std::function<void(Stage::RasterPainter &)> &draw) override;
};

#endif  // IMAGEPAINTERGL_H
