// The OpenGL drawing of toonzlib's TTextureStyle, out of imagestyles.cpp
// with step 17.1e of doc/nexttoonz_core_noqt.md, unchanged: named drawers of
// tnzcore's seam (tglentries.h), as tnzglview's for tnzcore's styles.
// ToonzGlView::install() sets them.

#include "toonz/toonzglview.h"
#include "toonz/imagestyles.h"

#include "tglentries.h"
#include "tglcanvasbridge.h"
#include "tgl.h"

namespace {

void drawTextureStroke(const TColorStyle &style, const TColorFunction *cf,
                       TStrokeOutline *outline, const TStroke *stroke) {
  const TTextureStyle &texture = static_cast<const TTextureStyle &>(style);
  {
    TLegacyGlCanvas gl;
    // The old function drew its two side lines with whatever line smoothing
    // its caller had set, which is what the canvas does through OpenGL.
    texture.drawStrokeOnCanvas(gl.canvas(), cf, outline, stroke,
                               glIsEnabled(GL_LINE_SMOOTH));
  }
  glDisable(GL_TEXTURE_2D);
}

void drawTextureRegion(const TColorStyle &style, const TColorFunction *cf,
                       bool antiAliasing, TRegionOutline &boundary) {
  const TTextureStyle &texture = static_cast<const TTextureStyle &>(style);
  {
    TLegacyGlCanvas gl;
    texture.drawRegionOnCanvas(gl.canvas(), cf, antiAliasing, boundary);
  }
  glDisable(GL_TEXTURE_2D);
}

}  // namespace

void ToonzGlView::installStyles() {
  TGLEntries::setDrawer("TTextureStyle::drawStroke",
                        reinterpret_cast<TGLEntries::AnyDrawer>(
                            static_cast<TGLEntries::OutlineStrokeDrawer>(
                                &drawTextureStroke)));
  TGLEntries::setDrawer(
      "TTextureStyle::drawRegion",
      reinterpret_cast<TGLEntries::AnyDrawer>(
          static_cast<TGLEntries::RegionDrawer>(&drawTextureRegion)));
}
