// toonzlib's OpenGL fallbacks for vector drawings on rasters
// (toonz/vectorrasterizergl.h), out of toonzimageutils.cpp,
// trasterimageutils.cpp, tcolumnfx.cpp and imagebuilders.cpp with step
// 17.1e of doc/nexttoonz_core_noqt.md (and stdfx's two particle fxs with
// step 19e), unchanged but for their inputs being
// parameters. ToonzGlView::install() installs them.

#include "toonz/toonzglview.h"
#include "toonz/vectorrasterizergl.h"

#include "tgl.h"
#include "tofflinegl.h"
#include "tvectorgl.h"
#include "tvectorimage.h"
#include "tvectorrenderdata.h"
#include "tpalette.h"
#include "tcolorstyles.h"
#include "tstroke.h"
#include "tstrokeprop.h"
#include "tregion.h"
#include "tthreadmessage.h"

#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QSurfaceFormat>

#include <cassert>
#include <memory>
#include <mutex>

namespace {

// One drawing at a time over the whole fallback (known issue 26): the render
// threads made, made current, drew on and destroyed their offline contexts
// at the same time, and shared a column fx's; with -nthreads 8 tcomposer
// crashed now and then (in QOffscreenSurface's destructor).
// (recursive: a style may be drawn by the fallback while it draws)
std::recursive_mutex glMutex;

class VectorRasterizerGlImpl final : public VectorRasterizerGl {
public:
  TRaster32P wholeImage(const TDimension& size, const TVectorRenderData& rd,
                        TVectorImage* vi) const override {
    std::lock_guard<std::recursive_mutex> lock(glMutex);
    // as particlesfx.cpp and iwa_particlesfx.cpp drew it until step 19e,
    // and ntconvertjob.cpp until 19h
    TOfflineGL* offlineGlContext = new TOfflineGL(size);
    offlineGlContext->makeCurrent();
    offlineGlContext->clear(TPixel32(0, 0, 0, 0));
    offlineGlContext->draw(TVectorImageP(vi), rd);
    TRaster32P ras = offlineGlContext->getRaster()->clone();
    delete offlineGlContext;
    return ras;
  }

  TRaster32P strokeOnWhite(const TDimension &size, const TVectorRenderData &rd,
                           TStroke *stroke) const override {
    std::lock_guard<std::recursive_mutex> lock(glMutex);
    TOfflineGL *gl = new TOfflineGL(size);
    gl->makeCurrent();
    gl->clear(TPixel32::White);

    tglDraw(rd, stroke);

    glFinish();

    TRaster32P ras = gl->getRaster();
    delete gl;
    return ras;
  }

  TRaster32P strokeOrFillOnWhite(const TDimension &size,
                                 const TVectorRenderData &rd, TStroke *stroke,
                                 TVectorImage *filled) const override {
    std::lock_guard<std::recursive_mutex> lock(glMutex);
    TOfflineGL *gl = new TOfflineGL(size);
    gl->makeCurrent();
    glClearColor(1, 1, 1, 1);
    glClear(GL_COLOR_BUFFER_BIT);

    if (filled)
      tglDraw(rd, filled);
    else
      tglDraw(rd, stroke);

    glFinish();
    TRaster32P ras = gl->getRaster();
    delete gl;
    return ras;
  }

  TRaster32P regionOnWhite(const TDimension &size, const TVectorRenderData &rd,
                           TRegion *region) const override {
    std::lock_guard<std::recursive_mutex> lock(glMutex);
    TOfflineGL *gl = new TOfflineGL(size);
    gl->makeCurrent();
    gl->clear(TPixel32::White);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0);

    tglDraw(rd, region);

    glDisable(GL_ALPHA_TEST);
    glPopAttrib();

    glFinish();
    TRaster32P ras = gl->getRaster();
    delete gl;
    return ras;
  }

  TRaster32P wholeStroke(const TRect &rect, TStroke *stroke, TPalette *palette,
                         bool doAnialias) const override {
    std::lock_guard<std::recursive_mutex> lock(glMutex);
  TOfflineGL *gl = new TOfflineGL(rect.getSize());
  gl->makeCurrent();
  gl->clear(TPixel32(0, 0, 0, 0));
  glEnable(GL_ALPHA_TEST);
  glAlphaFunc(GL_GREATER, 0);

  TPaletteP plt      = palette->clone();
  int styleId        = stroke->getStyle();
  TColorStyleP style = plt->getStyle(styleId);
  TTranslation affine(-convert(rect.getP00()));
  TVectorRenderData rd(affine, gl->getBounds(), plt.getPointer(), 0, true,
                       true);
  if (doAnialias)
    tglDraw(rd, stroke);
  else {
    TStrokeProp *prop = stroke->getProp();
    if (prop) prop->getMutex()->lock();

    if (!style->isStrokeStyle() || style->isEnabled() == false) {
      if (prop) prop->getMutex()->unlock();

      prop = 0;
    } else {
      if (!prop || style.getPointer() != prop->getColorStyle()) {
        if (prop) prop->getMutex()->unlock();

        stroke->setProp(style->makeStrokeProp(stroke));
        prop = stroke->getProp();
        if (prop) prop->getMutex()->lock();
      }
    }

    if (!prop) {
      // The old code returned here leaving the context to its caller,
      // which laid its pixels, all transparent, over the image: nothing.
      delete gl;
      return TRaster32P();
    }
    prop->getMutex()->lock();
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    prop->draw(rd);
    glPopAttrib();
  }
  glDisable(GL_ALPHA_TEST);
  glFinish();
  TRaster32P ras = gl->getRaster();
  gl->doneCurrent();
  delete gl;
  return ras;
  }

  TRaster32P regionOnTransparent(const TDimension &size,
                                 const TVectorRenderData &rd,
                                 TRegion *region) const override {
    std::lock_guard<std::recursive_mutex> lock(glMutex);
  TOfflineGL *gl = new TOfflineGL(size);
  gl->makeCurrent();
  gl->clear(TPixel32::Transparent);
  glPushAttrib(GL_ALL_ATTRIB_BITS);
  glEnable(GL_ALPHA_TEST);
  glAlphaFunc(GL_GREATER, 0);
  tglDraw(rd, region);
  glDisable(GL_ALPHA_TEST);
  glPopAttrib();
  glFinish();
  TRaster32P ras = gl->getRaster();
  gl->doneCurrent();
  delete gl;
  return ras;
  }

  void levelColumnFrame(std::shared_ptr<void> &context, const TDimension &size,
                        TVectorImage *vectorImage, const TVectorRenderData &rd,
                        const TRasterP &out) const override {
    std::lock_guard<std::recursive_mutex> lock(glMutex);
    // the fx's TOfflineGL, made again when its size is not the frame's: a
    // bigger one left from another frame drew a few edge pixels 1 or 2
    // levels apart, so with several threads the result hung on the order of
    // the frames (known issue 26)
    TOfflineGL *offlineContext = static_cast<TOfflineGL *>(context.get());
    if (!offlineContext || offlineContext->getLx() != size.lx ||
        offlineContext->getLy() != size.ly) {
      // the old one goes first, as it did
      context.reset();
      offlineContext = new TOfflineGL(size);
      // The fx lets go of it when it is destroyed, which the last render
      // thread to hold the fx does, while others may be drawing: that is one
      // of the fallback's uses of OpenGL too.
      context.reset(offlineContext, [](void *gl) {
        std::lock_guard<std::recursive_mutex> lock(glMutex);
        delete static_cast<TOfflineGL *>(gl);
      });
    }

    offlineContext->makeCurrent();
    offlineContext->clear(TPixel32(0, 0, 0, 0));
    offlineContext->draw(vectorImage, rd, true);

    offlineContext->getRaster(out);

    offlineContext->doneCurrent();
  }

  TRasterImageP rasterizerFrame(const TDimension &d,
                                const TVectorRenderData &rd, TVectorImage *vi,
                                const TRectD &bbox) const override {
    std::lock_guard<std::recursive_mutex> lock(glMutex);
    // Drawn on the context that is current, in a framebuffer object of its
    // own; the caller's framebuffer is bound again afterwards (known issue
    // 95: release() bound the context's default one, so a caller drawing in
    // a framebuffer object of its own, as ToonzGlView::renderFrame() with a
    // placed rectangle does for a Plastic level's texture, went on drawing
    // where nothing read it, and the attributes popped then did not fit that
    // framebuffer, an OpenGL error on Mesa). The framebuffer object was a
    // static, made again on every call all the same, and an offscreen surface
    // was made and never used.
    QOpenGLContext *context = QOpenGLContext::currentContext();
    assert(context);
    GLint previous = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previous);

    TRaster32P ras(d);

    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glMatrixMode(GL_MODELVIEW), glPushMatrix();
    glMatrixMode(GL_PROJECTION), glPushMatrix();
    {
      QOpenGLFramebufferObject fb(d.lx, d.ly);
      fb.bind();

      glViewport(0, 0, d.lx, d.ly);
      glClearColor(0, 0, 0, 0);
      glClear(GL_COLOR_BUFFER_BIT);

      glMatrixMode(GL_PROJECTION);
      glLoadIdentity();
      gluOrtho2D(bbox.x0, bbox.x1, bbox.y0, bbox.y1);

      glMatrixMode(GL_MODELVIEW);
      glLoadIdentity();

      tglDraw(rd, vi);

      glFlush();

      glReadPixels(0, 0, d.lx, d.ly, GL_BGRA, GL_UNSIGNED_BYTE,
                   ras->getRawData());

      context->functions()->glBindFramebuffer(GL_FRAMEBUFFER, previous);
    }
    glMatrixMode(GL_MODELVIEW), glPopMatrix();
    glMatrixMode(GL_PROJECTION), glPopMatrix();

    glPopAttrib();

    TRasterImageP ri = TRasterImageP(ras);

    int offsetX = bbox.x1 - (d.lx / 2);
    int offsetY = bbox.y1 - (d.ly / 2);
    ri->setOffset(TPoint(offsetX, offsetY));

    assert(glGetError() == 0);

    return ri;
  }
};

const VectorRasterizerGlImpl vectorRasterizerGlImpl;

}  // namespace

void ToonzGlView::installVectorRasterizer() {
  setVectorRasterizerGl(&vectorRasterizerGlImpl);
}
