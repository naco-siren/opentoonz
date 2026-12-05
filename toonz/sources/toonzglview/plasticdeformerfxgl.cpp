// PlasticDeformerFx's OpenGL fallback, out of toonzlib's
// plasticdeformerfx.cpp with step 17.1d of doc/nexttoonz_core_noqt.md
// (decision Q17.1-B), unchanged but for its inputs being parameters:
// registered with setPlasticDeformerGlFallback() by ToonzGlView::install().

#include "toonz/toonzglview.h"
#include "toonz/plasticdeformerfx.h"

#include "ext/plasticdeformerstorage.h"
#include "ext/ttexturesstorage.h"
#include "ext/meshutils.h"
#include "tmeshimage.h"
#include "tgl.h"
#include "tglview.h"
#include "trop.h"
#include "tatomicvar.h"
#include "toonz/tlog.h"

#include <QImage>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOffscreenSurface>
#include <QSurfaceFormat>
#include <QThread>

#include <cstring>
#include <memory>
#include <string>

namespace {

bool drawDeformedWithGl(TTile &tile, const TTile &inTile, const TRectD &bbox,
                        const TMeshImage &mi,
                        const PlasticDeformerDataGroup &dataGroup,
                        const TAffine &meshToTextureAff,
                        const TAffine &meshToTileAff,
                        const TRenderSettings &info, bool was64bit) {
  // Draw the textured mesh using the working approach
  {
    // Prepare texture
    TRaster32P tex(inTile.getRaster());
    TRop::depremultiply(tex);
    static TAtomicVar var;
    const std::string &texId = "render_tex " + std::to_string(++var);

    // Use the working context creation approach
    std::unique_ptr<QOpenGLContext> context(new QOpenGLContext());
    context->moveToThread(QThread::currentThread());

    // Share context with current if available
    if (QOpenGLContext::currentContext())
      context->setShareContext(QOpenGLContext::currentContext());

    context->setFormat(QSurfaceFormat::defaultFormat());

    if (!context->create()) {
      TSysLog::error("PlasticDeformerFx: Failed to create OpenGL context");
      tile.getRaster()->clear();
      return false;
    }

    if (!context->makeCurrent(
                 TGLView::qtSurface(info.m_offScreenSurface.get()))) {
      TSysLog::error("PlasticDeformerFx: Failed to make context current");
      tile.getRaster()->clear();
      return false;
    }

    TDimension d = tile.getRaster()->getSize();
    QOpenGLFramebufferObject fb(d.lx, d.ly);

    if (!fb.bind()) {
      TSysLog::error("PlasticDeformerFx: Failed to bind FBO");
      tile.getRaster()->clear();
      return false;
    }

    // Load texture
    TTexturesStorage *ts                = TTexturesStorage::instance();
    const DrawableTextureDataP &texData = ts->loadTexture(texId, tex, bbox);
    if (!texData) {
      TSysLog::error("PlasticDeformerFx: Failed to load texture data");
      fb.release();
      tile.getRaster()->clear();
      return false;
    }

    // Set up OpenGL for rendering
    glViewport(0, 0, d.lx, d.ly);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluOrtho2D(0, d.lx, 0, d.ly);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    // Use the working transformation
    tglMultMatrix(meshToTileAff);

    glEnable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);

    // Draw the mesh
    tglDraw(mi, *texData, meshToTextureAff, dataGroup);

    // Retrieve drawing and copy to output tile

    QImage img = fb.toImage().scaled(QSize(d.lx, d.ly), Qt::IgnoreAspectRatio,
                                     Qt::SmoothTransformation);
    int wrap   = tile.getRaster()->getLx() * sizeof(TPixel32);
    if (!was64bit) {
      uchar *srcPix = img.bits();
      uchar *dstPix = tile.getRaster()->getRawData() + wrap * (d.ly - 1);
      for (int y = 0; y < d.ly; y++) {
        memcpy(dstPix, srcPix, wrap);
        dstPix -= wrap;
        srcPix += wrap;
      }
    } else if (was64bit) {
      TRaster64P newRaster(tile.getRaster()->getSize());
      TRaster32P tempRaster(tile.getRaster()->getSize());
      uchar *srcPix = img.bits();
      uchar *dstPix = tempRaster.getPointer()->getRawData() + wrap * (d.ly - 1);
      for (int y = 0; y < d.ly; y++) {
        memcpy(dstPix, srcPix, wrap);
        dstPix -= wrap;
        srcPix += wrap;
      }
      TRop::convert(newRaster, tempRaster);
      int size = tile.getRaster()->getLx() * tile.getRaster()->getLy() *
                 sizeof(TPixel64);
      srcPix = newRaster.getPointer()->getRawData();
      dstPix = tile.getRaster()->getRawData();
      memcpy(dstPix, srcPix, size);
      // (the caller notes the 64 bits)
    }

    fb.release();

    // Cleanup context->getRaster(tile.getRaster());
    glFlush();
    glFinish();

    // Unload texture to prevent memory leaks
    // ts->unloadTexture(texId); // Auto-released ttexturesstorage??

    context->doneCurrent();
  }

  // Verify no OpenGL errors
  GLenum err = glGetError();
  if (err != GL_NO_ERROR) {
    TSysLog::warning("PlasticDeformerFx: OpenGL error after draw: " +
                     std::to_string(err));
  }
  return true;
}

}  // namespace

void ToonzGlView::installPlasticDeformerFx() {
  setPlasticDeformerGlFallback(&drawDeformedWithGl);
}
