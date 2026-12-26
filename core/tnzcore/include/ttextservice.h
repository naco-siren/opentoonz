#pragma once

#ifndef TTEXTSERVICE_H
#define TTEXTSERVICE_H

// The text service: what the core asks of a toolkit to put text (and a few
// pictures read from files) into rasters, measure it and format dates (step
// 18b of doc/nexttoonz_core_noqt.md, decisions Q18-A to Q18-D).
//
// The calls mirror the Qt ones the core made before, one for one (QFont,
// QFontMetricsF, QPainter, QImage's readers, QLocale), so that the built-in
// service of the desktop (tnzqt/ttextservice_qt.cpp) draws exactly what the
// core drew. The build without Qt has no built-in one: a program that wants
// text (the iPad shell) sets its own; without one, what needs it is left out
// and said so (the clapperboard and the frame numbers of toonzlib). Since
// step 19f stdfx's text and time code fxs use it, and the glare fx, whose
// iris is shapes and no text: for it the painter has a few drawing calls.

#include "tcommon.h"
#include "traster.h"

#include <memory>
#include <string>

#undef DVAPI
#undef DVVAR
#ifdef TVRENDER_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class TFilePath;

namespace TTextService {

//! A font as the core asks for one.
struct Font {
  //! the family; with hasFamily false the toolkit's default font as it
  //! comes (QFont()), family and all
  std::wstring family;
  bool hasFamily = false;
  //! the size in pixels (QFont::setPixelSize: one not above 0 is ignored
  //! and the default size kept); with pixelSize < 0 not set at all
  int pixelSize = -1;
  bool bold     = false;
  bool italic   = false;

  // Since step 19f (the text fxs):
  //! a font as its description says, in QFont::toString()'s format (what
  //! the text fx's font parameter stores, decision Q19-E (a)): when not
  //! empty, the font starts from it (QFont::fromString()) instead of
  //! QFont() and the family; pixelSize and the rest apply after
  std::wstring description;
  //! QFont(family, pointSize) instead of QFont() and the family (the time
  //! code fx's font): a size not above 0 is the toolkit's 12 points, not
  //! marked as set
  bool familyAndPointSize = false;
  int pointSize           = 0;
  //! QFont::setWeight() (0 to 99, QFont::Normal is 50); < 0: not set
  int weight = -1;
};

//! A point in pixels (QPointF).
struct Point {
  double x = 0, y = 0;
};

//! A solid pen (QPen(color)) and what is set on it.
struct Pen {
  TPixel32 color;
  double width   = 1;      //!< setWidthF()
  bool roundCap  = false;  //!< setCapStyle(Qt::RoundCap), else square
  bool miterJoin = false;  //!< setJoinStyle(Qt::MiterJoin), else bevel
};

//! A font's measures in whole pixels (QFontMetrics).
struct Metrics {
  int ascent            = 0;
  int height            = 0;
  int horizontalAdvance = 0;  //!< of the text asked about
};

//! A rectangle in pixels (QRectF).
struct Rect {
  double x = 0, y = 0, width = 0, height = 0;
};

//! How text is placed in a rectangle (Qt::Alignment's values).
enum Alignment : int {
  AlignLeft    = 0x0001,
  AlignRight   = 0x0002,
  AlignHCenter = 0x0004,
  AlignTop     = 0x0020,
  AlignBottom  = 0x0040,
  AlignVCenter = 0x0080,
  AlignCenter  = AlignHCenter | AlignVCenter,
  // since step 19f (the text fx)
  AlignJustify = 0x0008,
  TextWordWrap = 0x1000,  //!< Qt::TextWordWrap
  // the tools' bubbles
  TextDontClip = 0x0200  //!< Qt::TextDontClip
};

//! A picture read from a file (QImage(path)); a null one, 0 x 0, when the
//! file could not be read.
class DVAPI Image {
public:
  virtual ~Image();
  virtual int width() const  = 0;
  virtual int height() const = 0;
};

//! Draws into a raster (a QPainter on it). Coordinates are in pixels from
//! the raster's first byte (the top-left of a QImage over the same
//! memory), so a picture right side up in the core's sense needs
//! flipVertically(). Drawing ends with the painter.
class DVAPI Painter {
public:
  virtual ~Painter();

  //! QPainter::setFont, setPen(QColor), setPen(Qt::NoPen), setBrush(QColor)
  virtual void setFont(const Font &font)       = 0;
  virtual void setPen(const TPixel32 &color)   = 0;
  virtual void setNoPen()                      = 0;
  virtual void setBrush(const TPixel32 &color) = 0;
  //! a pen with a width, caps and joins (QPen; the text fx's border, the
  //! glare fx's iris)
  virtual void setPen(const Pen& pen) = 0;
  //! setTransform(QTransform().translate(0, height).scale(1, -1), true)
  virtual void flipVertically(int height) = 0;

  //! QPainter::drawRect(int, int, int, int), fillRect(QRect, QColor)
  virtual void drawRect(int x, int y, int width, int height) = 0;
  virtual void fillRect(int x, int y, int width, int height,
                        const TPixel32 &color)               = 0;
  //! QPainter::drawText(QRectF, flags, text), drawText(int, int, text)
  virtual void drawText(const Rect &rect, int alignment,
                        const std::wstring &text)                 = 0;
  virtual void drawText(int x, int y, const std::wstring &text) = 0;
  //! QPainter::drawImage(QRectF, QImage)
  virtual void drawImage(const Rect &rect, const Image &image) = 0;

  // What the glare fx draws its iris with (step 19f): only the calls it
  // makes, not a general canvas.
  //! setRenderHint(QPainter::Antialiasing, on)
  virtual void setAntialiasing(bool on) = 0;
  //! translate(QPointF), scale(qreal, qreal), on the transformation so far
  virtual void translate(double dx, double dy) = 0;
  virtual void scale(double sx, double sy)     = 0;
  //! setBrush(Qt::NoBrush)
  virtual void setNoBrush() = 0;
  //! drawRect(QRectF), drawLine(QPointF, QPointF), drawPolyline(points,
  //! count), drawPolygon(points, count)
  virtual void drawRect(const Rect& rect)                   = 0;
  virtual void drawLine(const Point& a, const Point& b)     = 0;
  virtual void drawPolyline(const Point* points, int count) = 0;
  virtual void drawPolygon(const Point* points, int count)  = 0;

  //! drawEllipse(QRectF), for the tools' hooks
  virtual void drawEllipse(const Rect &rect) = 0;

  //! the painter's font metrics (QPainter::fontMetrics()): height(),
  //! horizontalAdvance(text)
  virtual int fontHeight() const                                = 0;
  virtual int horizontalAdvance(const std::wstring &text) const = 0;
};

class DVAPI Service {
public:
  virtual ~Service();

  //! The default font's family (QFont().family()), which the scene file
  //! records for a font that names none.
  virtual std::wstring defaultFontFamily() const = 0;

  //! QFontMetricsF(font).boundingRect(rect, alignment, text)
  virtual Rect boundingRect(const Font &font, const Rect &rect, int alignment,
                            const std::wstring &text) const = 0;

  // Since step 19f (the text fxs):
  //! QFontMetrics(font): ascent(), height(), horizontalAdvance(text)
  virtual Metrics metrics(const Font& font, const std::wstring& text) const = 0;
  //! QFontMetrics(font).boundingRect(text): in whole pixels, from the start
  //! of the base line, y down (the tools' bubbles)
  virtual Rect textBounds(const Font &font, const std::wstring &text) const = 0;
  //! the font's description (QFont::toString()), which the text fx stores
  virtual std::wstring fontDescription(const Font& font) const = 0;
  //! the font's size in pixels (QFont::pixelSize(): -1 when it was given
  //! in points)
  virtual int fontPixelSize(const Font& font) const = 0;

  //! The picture in the file (QImage(path), Qt's readers), never null.
  virtual std::unique_ptr<Image> readImage(const TFilePath &path) const = 0;

  //! A painter on the raster's pixels, as a QImage of lx x ly with no
  //! padding between rows (the wrap is not looked at: QImage(data, lx, ly,
  //! format), as the core made it), its pixels premultiplied or not; null
  //! for an empty raster.
  virtual std::unique_ptr<Painter> paintOn(const TRaster32P &raster,
                                           bool premultiplied) const = 0;

  //! The date (with withTime, the date and time) at msecsSinceEpoch in the
  //! machine's time zone, in the long format of the locale named (a QLocale
  //! name, "en_US"), of the system's when the name is empty:
  //! QLocale::system().toString(QDate) or toString(QDateTime).
  virtual std::wstring formatDate(long long msecsSinceEpoch, bool withTime,
                                  const std::string &localeName) const = 0;
};

//! The current service; nullptr until a program sets one.
DVAPI Service *service();

//! Sets the service (not owned; it must outlive its use; nullptr: none) and
//! returns the one it replaces. The desktop's is Qt's (tnzqt; QtGui, a
//! QGuiApplication made before it draws).
DVAPI Service *setService(Service *service);

}  // namespace TTextService

#endif
