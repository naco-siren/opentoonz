// The flow paint brush's strokes on OpenGL: what Iwa_FlowPaintBrushFx
// (stdfx) uses where it does not draw them on a canvas.

#include "flowpaintbrushgl.h"

#include "iwa_flowpaintbrushfx.h"

#include "trop.h"

#include "tgl.h"
#include <QOpenGLFramebufferObject>
#include <QOffscreenSurface>

#include "tglview.h"
#include <QSurfaceFormat>
#include <QOpenGLContext>
#include <QImage>
#include <QOpenGLTexture>
#include <QColor>
#include <QPainter>

namespace {

void draw(TTile &tile, const FlowPaintBrushFxParam &p,
          const std::vector<TRasterP> &brushRasters, const TDimension &b_size,
          const std::vector<BrushVertex> &brushVertices,
          const std::vector<BrushStroke> &brushStrokes, int vCount,
          const TRenderSettings &ri) {
  GLfloat m[16] = {(float)p.hVec.x,
                   (float)p.hVec.y,
                   0.f,
                   0.f,
                   (float)p.vVec.x,
                   (float)p.vVec.y,
                   0.f,
                   0.f,
                   0.f,
                   0.f,
                   1.f,
                   0.f,
                   (float)p.origin_pos.x,
                   (float)p.origin_pos.y,
                   0.f,
                   1.f};

  QOpenGLContext *context = new QOpenGLContext();
  if (QOpenGLContext::currentContext())
    context->setShareContext(QOpenGLContext::currentContext());
  context->setFormat(QSurfaceFormat::defaultFormat());
  context->create();
  context->makeCurrent(TGLView::qtSurface(ri.m_offScreenSurface.get()));

  // the textures
  std::vector<QOpenGLTexture *> brushTextures;
  for (auto texRas : brushRasters) {
    QImage texImg(texRas->getRawData(), b_size.lx, b_size.ly,
                  QImage::Format_RGBA8888);
    // three times as wide: a margin to either side
    if (p.anti_jaggy) {
      QImage resizedImage(texImg.width() * 3, texImg.height() * 2,
                          QImage::Format_RGBA8888);
      QPainter painter(&resizedImage);
      painter.setCompositionMode(QPainter::CompositionMode_Source);
      painter.fillRect(resizedImage.rect(), Qt::transparent);
      painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
      painter.drawImage(QPoint(texImg.width(), texImg.height() / 2), texImg);
      painter.end();
      texImg = resizedImage;
    }

    QOpenGLTexture *texture = new QOpenGLTexture(texImg.rgbSwapped());
    texture->setMinificationFilter(QOpenGLTexture::LinearMipMapLinear);
    texture->setMagnificationFilter(QOpenGLTexture::Linear);
    brushTextures.push_back(texture);
  }

  TDimensionI outDim = tile.getRaster()->getSize();

  // the drawing
  {
    std::unique_ptr<QOpenGLFramebufferObject> fb(
        new QOpenGLFramebufferObject(p.dim.lx, p.dim.ly));

    fb->bind();

    glViewport(0, 0, p.dim.lx, p.dim.ly);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluOrtho2D(0, p.dim.lx, 0, p.dim.ly);

    glMatrixMode(GL_MODELVIEW);

    glLoadIdentity();
    glLoadMatrixf(m);

    glDisable(GL_POLYGON_SMOOTH);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);

    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    {
      glVertexPointer(2, GL_DOUBLE, sizeof(BrushVertex), brushVertices.data());
      glTexCoordPointer(2, GL_DOUBLE, sizeof(BrushVertex),
                        (double *)brushVertices.data() + 2);
    }

    int first = 0;

    for (auto stroke : brushStrokes) {
      brushTextures[stroke.textureId]->bind();

      glColor4d(stroke.color.r, stroke.color.g, stroke.color.b, stroke.color.a);
      glDrawArrays(GL_TRIANGLE_STRIP, first, vCount);
      first += vCount;
    }

    glFlush();

    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);

    QImage img =
        fb->toImage().scaled(QSize(p.dim.lx, p.dim.ly), Qt::IgnoreAspectRatio,
                             Qt::SmoothTransformation);
    // the y axes point opposite ways
    QRect subRect(tile.m_pos.x - (int)std::round(p.bbox.getP00().x),
                  (int)std::round(p.bbox.getP01().y) - tile.m_pos.y - outDim.ly,
                  outDim.lx, outDim.ly);
    QImage subImg = img.copy(subRect);

    TRaster32P ras32 = tile.getRaster();
    TRaster64P ras64 = tile.getRaster();
    TRaster32P resultRas;
    if (ras32)
      resultRas = ras32;
    else if (ras64) {
      resultRas = TRaster32P(outDim.lx, outDim.ly);
      resultRas->lock();
    }

    for (int y = 0; y < outDim.ly; y++) {
      QRgb *rgb_p =
          reinterpret_cast<QRgb *>(subImg.scanLine(outDim.ly - 1 - y));
      TPixel32 *dst_p = resultRas->pixels(y);
      for (int x = 0; x < outDim.lx; x++, rgb_p++, dst_p++) {
        (*dst_p).r = (unsigned char)qRed(*rgb_p);
        (*dst_p).g = (unsigned char)qGreen(*rgb_p);
        (*dst_p).b = (unsigned char)qBlue(*rgb_p);
        (*dst_p).m = (unsigned char)qAlpha(*rgb_p);
      }
    }

    if (ras64) {
      TRop::convert(ras64, resultRas);
      resultRas->unlock();
    }

    fb->release();
  }
  context->deleteLater();

  for (auto tex : brushTextures) {
    delete tex;
  }
}

}  // namespace

void installFlowPaintBrushGl() { setFlowPaintBrushOpenGl(&draw); }
