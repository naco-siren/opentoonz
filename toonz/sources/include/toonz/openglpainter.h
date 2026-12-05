#pragma once

#ifndef OPENGLPAINTER_H
#define OPENGLPAINTER_H

// Stage::OpenGlPainter, the viewer's 3D-capable camera-stand painter, out of
// stagevisitor.h (step 17.1b of doc/nexttoonz_core_noqt.md): it draws with
// OpenGL only, on the interactive canvas: the interface's OpenGL library's
// (toonzglview) since 17.1d.

#include "toonz/stagevisitor.h"

#undef DVAPI
#undef DVVAR
#ifdef TOONZGLVIEW_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

namespace Stage {

//! The derived Stage::Visitor responsible for camera-stand rendering in 3D mode
class DVAPI OpenGlPainter final : public Visitor  // Yep, the name sucks...
{
  TAffine m_viewAff;
  TRect m_clipRect;
  bool m_camera3d;
  double m_phi;
  int m_maskLevel;
  bool m_isViewer, m_alphaEnabled, m_paletteHasChanged;
  double m_minZ;

public:
  OpenGlPainter(const TAffine &viewAff, const TRect &rect,
                const ImagePainter::VisualSettings &vs, bool isViewer,
                bool isAlphaEnabled);

  bool isViewer() const { return m_isViewer; }
  void enableCamera3D(bool on) { m_camera3d = on; }
  void setPhi(double phi) { m_phi = phi; }
  void setPaletteHasChanged(bool on) { m_paletteHasChanged = on; }

  void onImage(const Stage::Player &data) override;
  void onVectorImage(TVectorImage *vi, const Stage::Player &data);
  void onRasterImage(TRasterImage *ri, const Stage::Player &data) override;
  void onToonzImage(TToonzImage *ti, const Stage::Player &data);

  void beginMask() override;
  void endMask() override;
  void enableMask() override;
  void disableMask() override;

  double getMinZ() const { return m_minZ; }
};

}  // namespace Stage

#endif  // OPENGLPAINTER_H
