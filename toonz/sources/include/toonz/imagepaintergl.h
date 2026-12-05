#pragma once

#ifndef IMAGEPAINTERGL_H
#define IMAGEPAINTERGL_H

// ImagePainter::paintImage(), the flipbook's and the viewer's way of drawing
// one image with OpenGL, out of imagepainter.h (step 17.1b of
// doc/nexttoonz_core_noqt.md): the settings stay in the core, the drawing
// is the interface's OpenGL library's (toonzglview) since 17.1c.

#include "toonz/imagepainter.h"

#undef DVAPI
#undef DVVAR
#ifdef TOONZGLVIEW_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

namespace ImagePainter {

DVAPI void paintImage(const TImageP &image, const TDimension &imageSize,
                      const TDimension &viewerSize, const TAffine &aff,
                      const VisualSettings &visualSettings,
                      const CompareSettings &compareSettings,
                      const TRect &loadbox);

}  // namespace ImagePainter

#endif  // IMAGEPAINTERGL_H
