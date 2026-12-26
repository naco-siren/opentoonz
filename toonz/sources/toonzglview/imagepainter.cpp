#include "toonz/imagepaintergl.h"

#include "tgl.h"
#include "tglcanvasbridge.h"
#include "trop.h"
#include "tvectorgl.h"
#include "tvectorimage.h"
#include "tvectorrenderdata.h"

#include "toonz/stagevisitor.h"

#include <algorithm>

namespace {

// The modelview matrix, for as long as this lives.
struct Matrix {
  explicit Matrix(const TAffine &aff) {
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    tglMultMatrix(aff);
  }
  ~Matrix() { glPopMatrix(); }
};

GLboolean on(int channels, int channel) {
  return !channels || (channels & channel) ? GL_TRUE : GL_FALSE;
}

}  // namespace

//-----------------------------------------------------------------------------

void TGlImageSurface::clear(const TCanvasColor &color) {
  glClearColor(color.r, color.g, color.b, color.a);
  glClear(GL_COLOR_BUFFER_BIT);
}

//-----------------------------------------------------------------------------

void TGlImageSurface::putRaster(const TRasterP &ras, const Put &put) {
  GLenum type = TGL_TYPE;
  if (ras->getPixelSize() == 8)
    type = TGL_TYPE16;
  else if (ras->getPixelSize() == 16)
    type = TGL_TYPE32F;

  Matrix matrix((TAffine()));
  glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_SCISSOR_BIT);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_DITHER);
  glDisable(GL_LOGIC_OP);
  glDisable(GL_STENCIL_TEST);
  if (put.over) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  } else
    glDisable(GL_BLEND);
  if (put.clip) {
    const TRect &c = *put.clip;
    glEnable(GL_SCISSOR_TEST);
    glScissor(c.x0, c.y0, std::max(c.getLx(), 0), std::max(c.getLy(), 0));
  }
  glColorMask(on(put.channels, TRop::RChan), on(put.channels, TRop::GChan),
              on(put.channels, TRop::BChan), GL_TRUE);

  // glRasterPos2d() would drop the whole raster for a corner outside of the
  // window; glBitmap() moves on from one that is inside.
  glRasterPos2d(0, 0);
  glBitmap(0, 0, 0, 0, (GLfloat)put.pos.x, (GLfloat)put.pos.y, nullptr);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, ras->getWrap());
  ras->lock();
  glDrawPixels(ras->getLx(), ras->getLy(), TGL_FMT, type, ras->getRawData());
  ras->unlock();
  glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
  glPopAttrib();
}

//-----------------------------------------------------------------------------

void TGlImageSurface::drawVectorImage(const TAffine &place,
                                      const TVectorRenderData &rd,
                                      const TVectorImage *image) {
  Matrix matrix(TTranslation(m_vectorOffset) * place);
  tglDraw(rd, image);
}

//-----------------------------------------------------------------------------

void TGlImageSurface::drawOnCanvas(const std::function<void(TCanvas &)> &draw) {
  Matrix matrix((TAffine()));
  glPushAttrib(GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT | GL_ENABLE_BIT |
               GL_LINE_BIT);
  glDisable(GL_DEPTH_TEST);
  {
    TLegacyGlCanvas legacy(TGlCanvas::State::Own);
    draw(legacy.canvas());
  }
  glPopAttrib();
}

//-----------------------------------------------------------------------------

void TGlImageSurface::drawStage(
    const TAffine &view, const ImagePainter::VisualSettings &settings,
    const std::function<void(Stage::RasterPainter &)> &draw) {
  Matrix matrix(TTranslation(0.5 * m_size.lx, 0.5 * m_size.ly));
  Stage::RasterPainter painter(m_size, view, TRect(m_size), settings, false);
  draw(painter);
  painter.flushRasterImages();
}
