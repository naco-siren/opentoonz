// What the tools put into a drawing pixel by pixel (tools/toolraster.h), drawn
// with QPainter, as the Qt program always has.

#include "tools/toolraster.h"

#include "toonzqt/gutil.h"

#include "tstroke.h"

#include <QImage>
#include <QPainter>
#include <QPainterPath>

namespace {

const QVector<QRgb> &grays() {
  static const QVector<QRgb> table = [] {
    QVector<QRgb> t;
    for (int i = 0; i < 256; i++) t.append(QColor(i, i, i).rgb());
    return t;
  }();
  return table;
}

// The raster itself, not a copy.
QImage imageOf(const TRasterP &ras, bool premultiplied = false) {
  QImage image;
  if (TRaster32P ras32 = ras)
    image = QImage(ras->getRawData(), ras->getLx(), ras->getLy(),
                   premultiplied ? QImage::Format_ARGB32_Premultiplied
                                 : QImage::Format_ARGB32);
  else if (TRasterGR8P ras8 = ras) {
    image = QImage(ras->getRawData(), ras->getLx(), ras->getLy(),
                   ras->getWrap(), QImage::Format_Indexed8);
    image.setColorTable(grays());
  }
  return image;
}

QRadialGradient gradient(const BrushPad &pad) {
  const double halfSize = pad.m_size * 0.5;
  QRadialGradient rd(QPointF(halfSize, halfSize), halfSize,
                     QPointF(halfSize, halfSize));
  for (const auto &stop : pad.m_stops)
    rd.setColorAt(stop.first, QColor(0, 0, 0, stop.second));
  return rd;
}

QTransform tipTransform(const TThickPoint &p, double size) {
  const double radius = p.thick * 0.5, scale = radius / (size * 0.5);
  return QTransform(scale, 0.0, 0.0, scale, p.x - radius, p.y - radius);
}

// The tips of rect, in color.
QImage coloredTips(const TRaster32P &tips, const QColor &color,
                   const QRect &rect) {
  QImage app(rect.size(), QImage::Format_ARGB32_Premultiplied);
  QPainter p(&app);
  p.setBrush(color);
  p.drawRect(app.rect().adjusted(-1, -1, 0, 0));
  p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
  p.drawImage(QPoint(), imageOf(tips), rect);
  return app;
}

//-----------------------------------------------------------------------------

class ToolRasterQt final : public TToolRaster {
  static void paintGray(const TRasterP &ras, const TRasterP &backup,
                        const QImage &app, const TRect &rect, double opacity) {
    QImage image = imageOf(backup).copy(toQRect(rect));
    image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied, grays());

    QPainter p(&image);
    p.setOpacity(opacity);
    p.drawImage(QPoint(), app, app.rect());
    p.end();
    image = image.convertToFormat(QImage::Format_Indexed8, grays());

    ras->copy(TRasterGR8P(image.width(), image.height(), image.bytesPerLine(),
                          (TPixelGR8 *)image.bits(), false),
              rect.getP00());
  }

public:
  void addTip(const TRaster32P &tips, const BrushPad &pad, const TThickPoint &p,
              double opacity) const override {
    QImage image = imageOf(tips);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(gradient(pad));
    painter.setTransform(tipTransform(p, pad.m_size), false);
    painter.setOpacity(opacity);
    painter.drawEllipse(0, 0, pad.m_size, pad.m_size);
  }

  void stampDisk(const TRaster32P &tips, const TThickPoint &p,
                 double opacity) const override {
    const int size = 256;
    QImage image   = imageOf(tips);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setTransform(tipTransform(p, size), false);
    painter.setOpacity(opacity);
    painter.setCompositionMode(QPainter::CompositionMode_DestinationAtop);
    painter.setBrush(QColor(0, 0, 0, 255));
    painter.drawEllipse(0, 0, size, size);
  }

  void paint(const TRasterP &ras, const TRasterP &backup,
             const TRaster32P &tips, const TPixel32 &color, const TRect &rect,
             double opacity) const override {
    const QRect qRect = toQRect(rect);
    const QImage app =
        coloredTips(tips, QColor(color.r, color.g, color.b), qRect);
    if (ras->getPixelSize() != 4)
      return paintGray(ras, backup, app, rect, opacity);

    QImage image = imageOf(ras, true);
    QPainter p(&image);
    p.setClipRect(qRect);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.drawImage(qRect, imageOf(backup, true), qRect);
    p.end();

    p.begin(&image);
    p.setOpacity(opacity);
    p.drawImage(qRect, app, app.rect());
  }

  void erase(const TRasterP &ras, const TRasterP &backup,
             const TRaster32P &tips, const TRect &rect,
             double opacity) const override {
    const QRect qRect = toQRect(rect);
    if (ras->getPixelSize() != 4)
      return paintGray(ras, backup,
                       coloredTips(tips, QColor(255, 255, 255), qRect), rect,
                       opacity);
    QImage image = imageOf(ras, true);
    QPainter p(&image);
    p.setClipRect(qRect);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.drawImage(qRect, imageOf(backup, true), qRect);
    p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    p.setOpacity(opacity);
    p.drawImage(qRect, imageOf(tips), qRect);
  }

  TRaster32P fillShape(const TStroke &outline, const TDimension &size,
                       const TPoint &origin, bool antialias) const override {
    QImage img(size.lx, size.ly, QImage::Format_ARGB32);
    img.fill(Qt::transparent);
    TStroke stroke(outline);
    QPainter p(&img);
    p.setPen(QPen(Qt::black, 1, Qt::SolidLine));
    p.setBrush(Qt::black);
    p.setRenderHint(QPainter::Antialiasing, antialias);
    p.translate(-toQPoint(origin));
    p.drawPath(strokeToPainterPath(&stroke));
    p.end();
    return rasterFromQImage(img, true, false);
  }
};

//-----------------------------------------------------------------------------

struct Installer {
  Installer() { TToolRaster::install(new ToolRasterQt); }  // for good
} installer;

}  // namespace
