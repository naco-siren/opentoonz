#pragma once

#ifndef TTEXTSERVICE_H
#define TTEXTSERVICE_H

// The text service: what the core asks of a toolkit to put text (and a few
// pictures read from files) into rasters, measure it and format dates (step
// 18b of doc/nexttoonz_core_noqt.md, decisions Q18-A to Q18-D).
//
// The calls mirror the Qt ones the core made before, one for one (QFont,
// QFontMetricsF, QPainter, QImage's readers, QLocale), so that the built-in
// service of the build with Qt (ttextservice_qt.cpp) draws exactly what the
// core drew. The build without Qt has no built-in one: a program that wants
// text (the iPad shell) sets its own; without one, what needs it is left out
// and said so (the clapperboard and the frame numbers of toonzlib).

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
  AlignCenter  = AlignHCenter | AlignVCenter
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

//! The current service; nullptr when there is none (the build without Qt,
//! until a program sets one).
DVAPI Service *service();

//! Sets the service (not owned; it must outlive its use) and returns the
//! one it replaces; nullptr restores the built-in one: Qt's in the build
//! with Qt (QtGui, a QGuiApplication made before it draws), none without.
DVAPI Service *setService(Service *service);

//! A marker, not a service: after setService(none()) there is no service
//! (service() is nullptr), as in the build without Qt; for the tests of
//! what goes without one, there and in the build with Qt.
DVAPI Service *none();

}  // namespace TTextService

#endif
