// The text service of the build with Qt (ttextservice.h, step 18b of
// doc/nexttoonz_core_noqt.md): the Qt calls the core made itself before,
// one for one.

#include "qtservices.h"

#include "ttextservice.h"

#include "tfilepath.h"

#include <QColor>
#include <QDateTime>
#include <QFont>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QImage>
#include <QLocale>
#include <QPainter>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QTransform>

#include <vector>

namespace {

QString qs(const std::wstring &s) { return QString::fromStdWString(s); }

QColor qcolor(const TPixel32 &c) { return QColor(c.r, c.g, c.b, c.m); }

QRectF qrect(const TTextService::Rect &r) {
  return QRectF(r.x, r.y, r.width, r.height);
}

// QFont() and what the core set on it
QFont qfont(const TTextService::Font &f) {
  QFont font;
  if (!f.description.empty())
    font.fromString(qs(f.description));
  else if (f.familyAndPointSize)
    font = QFont(qs(f.family), f.pointSize);
  else if (f.hasFamily)
    font.setFamily(qs(f.family));
  if (f.pixelSize >= 0) font.setPixelSize(f.pixelSize);
  if (f.weight >= 0) font.setWeight(f.weight);
  // set only when asked, as the core did: setBold(false) would mark the
  // weight as set
  if (f.bold) font.setBold(true);
  if (f.italic) font.setItalic(true);
  return font;
}

std::vector<QPointF> qpoints(const TTextService::Point* points, int count) {
  std::vector<QPointF> qp;
  qp.reserve(count);
  for (int i = 0; i < count; ++i) qp.emplace_back(points[i].x, points[i].y);
  return qp;
}

class QtImage final : public TTextService::Image {
public:
  QImage m_image;
  explicit QtImage(const QImage &image) : m_image(image) {}
  int width() const override { return m_image.width(); }
  int height() const override { return m_image.height(); }
};

class QtPainter final : public TTextService::Painter {
  TRaster32P m_raster;  // kept while the image is over its pixels
  QImage m_image;
  QPainter m_painter;

public:
  QtPainter(const TRaster32P &raster, bool premultiplied)
      : m_raster(raster)
      , m_image(raster->getRawData(), raster->getLx(), raster->getLy(),
                premultiplied ? QImage::Format_ARGB32_Premultiplied
                              : QImage::Format_ARGB32)
      , m_painter(&m_image) {}
  ~QtPainter() override { m_painter.end(); }

  void setFont(const TTextService::Font &font) override {
    m_painter.setFont(qfont(font));
  }
  void setPen(const TPixel32 &color) override {
    m_painter.setPen(qcolor(color));
  }
  void setNoPen() override { m_painter.setPen(Qt::NoPen); }
  void setPen(const TTextService::Pen& p) override {
    QPen pen(qcolor(p.color));
    pen.setWidthF(p.width);
    if (p.roundCap) pen.setCapStyle(Qt::RoundCap);
    if (p.miterJoin) pen.setJoinStyle(Qt::MiterJoin);
    m_painter.setPen(pen);
  }
  void setAntialiasing(bool on) override {
    m_painter.setRenderHint(QPainter::Antialiasing, on);
  }
  void translate(double dx, double dy) override {
    m_painter.translate(QPointF(dx, dy));
  }
  void scale(double sx, double sy) override { m_painter.scale(sx, sy); }
  void setNoBrush() override { m_painter.setBrush(Qt::NoBrush); }
  void drawRect(const TTextService::Rect& rect) override {
    m_painter.drawRect(qrect(rect));
  }
  void drawLine(const TTextService::Point& a,
                const TTextService::Point& b) override {
    m_painter.drawLine(QPointF(a.x, a.y), QPointF(b.x, b.y));
  }
  void drawPolyline(const TTextService::Point* points, int count) override {
    m_painter.drawPolyline(qpoints(points, count).data(), count);
  }
  void drawPolygon(const TTextService::Point* points, int count) override {
    m_painter.drawPolygon(qpoints(points, count).data(), count);
  }
  void drawEllipse(const TTextService::Rect &rect) override {
    m_painter.drawEllipse(qrect(rect));
  }
  void setBrush(const TPixel32 &color) override {
    m_painter.setBrush(qcolor(color));
  }
  void flipVertically(int height) override {
    QTransform transform;
    m_painter.setTransform(transform.translate(0, height).scale(1, -1), true);
  }
  void drawRect(int x, int y, int width, int height) override {
    m_painter.drawRect(x, y, width, height);
  }
  void fillRect(int x, int y, int width, int height,
                const TPixel32 &color) override {
    m_painter.fillRect(QRect(x, y, width, height), qcolor(color));
  }
  void drawText(const TTextService::Rect &rect, int alignment,
                const std::wstring &text) override {
    m_painter.drawText(qrect(rect), alignment, qs(text));
  }
  void drawText(int x, int y, const std::wstring &text) override {
    m_painter.drawText(x, y, qs(text));
  }
  void drawImage(const TTextService::Rect &rect,
                 const TTextService::Image &image) override {
    m_painter.drawImage(qrect(rect), static_cast<const QtImage &>(image).m_image);
  }
  int fontHeight() const override { return m_painter.fontMetrics().height(); }
  int horizontalAdvance(const std::wstring &text) const override {
    return m_painter.fontMetrics().horizontalAdvance(qs(text));
  }
};

class QtService final : public TTextService::Service {
public:
  std::wstring defaultFontFamily() const override {
    return QFont().family().toStdWString();
  }

  TTextService::Rect boundingRect(const TTextService::Font &font,
                                  const TTextService::Rect &rect,
                                  int alignment,
                                  const std::wstring &text) const override {
    QRectF r =
        QFontMetricsF(qfont(font)).boundingRect(qrect(rect), alignment, qs(text));
    return {r.x(), r.y(), r.width(), r.height()};
  }

  TTextService::Metrics metrics(const TTextService::Font& font,
                                const std::wstring& text) const override {
    QFontMetrics fm(qfont(font));
    TTextService::Metrics m;
    m.ascent            = fm.ascent();
    m.height            = fm.height();
    m.horizontalAdvance = fm.horizontalAdvance(qs(text));
    return m;
  }

  TTextService::Rect textBounds(const TTextService::Font &font,
                                const std::wstring &text) const override {
    const QRect r = QFontMetrics(qfont(font)).boundingRect(qs(text));
    return {double(r.x()), double(r.y()), double(r.width()),
            double(r.height())};
  }

  std::wstring fontDescription(const TTextService::Font& font) const override {
    return qfont(font).toString().toStdWString();
  }

  int fontPixelSize(const TTextService::Font& font) const override {
    return qfont(font).pixelSize();
  }

  std::unique_ptr<TTextService::Image> readImage(
      const TFilePath &path) const override {
    return std::unique_ptr<TTextService::Image>(
        new QtImage(QImage(qs(path.getWideString()))));
  }

  std::unique_ptr<TTextService::Painter> paintOn(
      const TRaster32P &raster, bool premultiplied) const override {
    if (!raster || raster->getLx() <= 0 || raster->getLy() <= 0) return nullptr;
    return std::unique_ptr<TTextService::Painter>(
        new QtPainter(raster, premultiplied));
  }

  std::wstring formatDate(long long msecsSinceEpoch, bool withTime,
                          const std::string &localeName) const override {
    const QLocale locale = localeName.empty()
                               ? QLocale::system()
                               : QLocale(QString::fromStdString(localeName));
    const QDateTime at   = QDateTime::fromMSecsSinceEpoch(msecsSinceEpoch);
    return (withTime ? locale.toString(at) : locale.toString(at.date()))
        .toStdWString();
  }
};

}  // namespace

TTextService::Service *textServiceWithQt() {
  static QtService service;
  return &service;
}
