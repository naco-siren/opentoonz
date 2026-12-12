// The OpenGL renders of scenes, out of toonzlib's toonzscene.cpp with step
// 17.1d of doc/nexttoonz_core_noqt.md (decisions Q17.1-B, D), unchanged:
// the whole-frame fallback of ToonzScene::renderFrame() (registered with
// ToonzScene::setGlFrameRenderer() by ToonzGlView::install()) and the
// render in a placed rectangle (meshify, Plastic textures).

#include "toonz/toonzglview.h"

#include "toonz/toonzscene.h"
#include "toonz/txsheet.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/stage.h"
#include "toonz/stagevisitor.h"
#include "toonz/imagepainter.h"
#include "tofflinegl.h"
#include "tgl.h"
#include "trop.h"

#include <QImage>

#include <cstring>
#include <memory>

#if defined(MACOSX) || defined(LINUX) || defined(FREEBSD)
#include <QSurfaceFormat>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#endif

namespace {

// The whole frame with OpenGL, when the CPU could not draw it.
void renderFrameWithGl(const ToonzScene &scene, const TRaster32P &ras, int row,
                       const TXsheet *xsh, const TAffine &viewAff,
                       const TRect &clipRect,
                       const ImagePainter::VisualSettings &vs,
                       bool checkFlags) {

  TOfflineGL ogl(ras->getSize());

  ogl.makeCurrent();
  {
    glTranslated(0.5 * ras->getLx(), 0.5 * ras->getLy(), 0.0);

    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    Stage::RasterPainter painter(ras->getSize(), viewAff, clipRect, vs,
                                 checkFlags);
    Stage::visit(painter, const_cast<ToonzScene *>(&scene),
                 const_cast<TXsheet *>(xsh), row);

    painter.flushRasterImages();
    glFlush();

    TRop::over(ras, ogl.getRaster());
  }
  ogl.doneCurrent();
}

}  // namespace

//-----------------------------------------------------------------------------

void ToonzGlView::installSceneRenders() {
  ToonzScene::setGlFrameRenderer(&renderFrameWithGl);
}

//-----------------------------------------------------------------------------

//! Performs a camera-stand render of the specified xsheet in the specified
//! placedRect,
//! with known world/placed reference change - and returns the result in a
//! 32-bit raster.

void ToonzGlView::renderFrame(const ToonzScene &scene, const TRaster32P &ras,
                              int row, const TXsheet *xsh,
                              const TRectD &placedRect,
                              const TAffine &worldToPlacedAff) {
  // Build reference change affines
  const TAffine &placedToOglRefAff =
      TScale(ras->getLx() / placedRect.getLx(),
             ras->getLy() / placedRect.getLy()) *
      TTranslation(-0.5 * (placedRect.x0 + placedRect.x1),
                   -0.5 * (placedRect.y0 + placedRect.y1));

  const TAffine &cameraAff =
      xsh->getPlacement(xsh->getStageObjectTree()->getCurrentCameraId(), row);

  const TAffine &worldToOglRefAff =
      placedToOglRefAff * worldToPlacedAff * cameraAff.inv();

  TRect clipRect(ras->getBounds());

// fix for plastic tool applied to subxsheet
#if defined(MACOSX) || defined(LINUX) || defined(FREEBSD)
  QSurfaceFormat format;
  format.setProfile(QSurfaceFormat::CompatibilityProfile);

  std::unique_ptr<QOffscreenSurface> surface(new QOffscreenSurface());
  surface->setFormat(format);
  surface->create();

  glPushAttrib(GL_ALL_ATTRIB_BITS);
  glMatrixMode(GL_MODELVIEW), glPushMatrix();
  glMatrixMode(GL_PROJECTION), glPushMatrix();
#else
  TOfflineGL ogl(ras->getSize());
  ogl.makeCurrent();
#endif
  {
#if defined(MACOSX) || defined(LINUX) || defined(FREEBSD)
    std::unique_ptr<QOpenGLFramebufferObject> fb(
        new QOpenGLFramebufferObject(ras->getLx(), ras->getLy()));

    fb->bind();
    assert(glGetError() == GL_NO_ERROR);

    glViewport(0, 0, ras->getLx(), ras->getLy());

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluOrtho2D(0, ras->getLx(), 0, ras->getLy());

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
#endif
    glTranslated(0.5 * ras->getLx(), 0.5 * ras->getLy(), 0.0);

    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    ImagePainter::VisualSettings vs;
    vs.m_plasticVisualSettings.m_drawMeshesWireframe = false;

    Stage::RasterPainter painter(ras->getSize(), worldToOglRefAff, clipRect, vs,
                                 false);
    Stage::visit(painter, const_cast<ToonzScene *>(&scene),
                 const_cast<TXsheet *>(xsh), row);

    painter.flushRasterImages();
    glFlush();
#if defined(MACOSX) || defined(LINUX) || defined(FREEBSD)
    QImage img =
        fb->toImage().scaled(QSize(ras->getLx(), ras->getLy()),
                             Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

    int wrap      = ras->getLx() * sizeof(TPixel32);
    uchar *srcPix = img.bits();
    uchar *dstPix = ras->getRawData() + wrap * (ras->getLy() - 1);
    for (int y = 0; y < ras->getLy(); y++) {
      memcpy(dstPix, srcPix, wrap);
      dstPix -= wrap;
      srcPix += wrap;
    }
    fb->release();
    assert(glGetError() == GL_NO_ERROR);
#else
    TRop::over(ras, ogl.getRaster());
#endif
  }
#if defined(MACOSX) || defined(LINUX) || defined(FREEBSD)
  glMatrixMode(GL_MODELVIEW), glPopMatrix();
  glMatrixMode(GL_PROJECTION), glPopMatrix();

  glPopAttrib();
#else
  ogl.doneCurrent();
#endif
}
