// The text service built into the build with Qt (ttextservice_qt.cpp, step
// 18b of doc/nexttoonz_core_noqt.md) against Qt itself: each call does what
// the Qt calls it stands for did, on the same inputs, in the same process.
// And the dates with a fixed locale and time (decision Q18-D: the system's
// locale and the clock stay out of the tests).

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tfilepath.h"
#include "traster.h"
#include "ttextoutlines.h"
#include "ttextservice.h"

#include <QColor>
#include <QDateTime>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QImage>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QRawFont>
#include <QString>
#include <QTransform>

#include <cstring>
#include <string>

using nexttoonz_test::fixturePath;

namespace {

TTextService::Service &qtService() {
  TTextService::Service *s = TTextService::service();
  EXPECT_NE(nullptr, s);
  return *s;
}

TTextService::Font font(const wchar_t *family, int pixelSize, bool bold,
                        bool italic) {
  TTextService::Font f;
  if (family) {
    f.family    = family;
    f.hasFamily = true;
  }
  f.pixelSize = pixelSize;
  f.bold      = bold;
  f.italic    = italic;
  return f;
}

QFont qfont(const wchar_t *family, int pixelSize, bool bold, bool italic) {
  QFont f;
  if (family) f.setFamily(QString::fromWCharArray(family));
  if (pixelSize >= 0) f.setPixelSize(pixelSize);
  if (bold) f.setBold(true);
  if (italic) f.setItalic(true);
  return f;
}

const wchar_t *const texts[] = {L"", L"0042", L"Lorem ipsum\ndolor sit amet",
                                L"été 日本 scène_01: 0007"};

bool sameBytes(const TRaster32P &a, const QImage &b) {
  for (int y = 0; y < a->getLy(); ++y)
    if (memcmp(a->pixels(y), b.constScanLine(y), size_t(a->getLx()) * 4))
      return false;
  return true;
}

}  // namespace

TEST(TextService, DefaultFamilyIsQFonts) {
  EXPECT_EQ(QFont().family().toStdWString(), qtService().defaultFontFamily());
}

TEST(TextService, BoundingRectIsQFontMetricsFs) {
  const QRectF rect(10.5, 20.25, 300.75, 80.5);
  for (const wchar_t *family : {(const wchar_t *)nullptr, L"Helvetica"})
    for (int size : {-1, 0, 7, 100})
      for (bool bold : {false, true})
        for (int align : {TTextService::AlignLeft | TTextService::AlignTop,
                          int(TTextService::AlignCenter)})
          for (const wchar_t *text : texts) {
            const QRectF want =
                QFontMetricsF(qfont(family, size, bold, !bold))
                    .boundingRect(rect, align, QString::fromWCharArray(text));
            const TTextService::Rect got = qtService().boundingRect(
                font(family, size, bold, !bold),
                {rect.x(), rect.y(), rect.width(), rect.height()}, align, text);
            EXPECT_EQ(want.x(), got.x);
            EXPECT_EQ(want.y(), got.y);
            EXPECT_EQ(want.width(), got.width);
            EXPECT_EQ(want.height(), got.height);
          }
}

// Every painter call, on a raster and on a QImage over a copy of it: the
// same bytes, premultiplied or not.
TEST(TextService, PainterIsQPainter) {
  for (bool premultiplied : {false, true}) {
    TRaster32P ras(160, 90);
    for (int y = 0; y < 90; ++y)
      for (int x = 0; x < 160; ++x)
        ras->pixels(y)[x] = TPixel32(x, y, 128, premultiplied ? 255 : 200);
    TRaster32P copy = ras->clone(), before = ras->clone();
    QImage img(copy->getRawData(), 160, 90,
               premultiplied ? QImage::Format_ARGB32_Premultiplied
                             : QImage::Format_ARGB32);
    const QString path =
        fixturePath("drawings/bg_gradient.0001.png").getQString();
    int gotHeight, gotAdvance, wantHeight, wantAdvance;
    {
      std::unique_ptr<TTextService::Painter> p =
          qtService().paintOn(ras, premultiplied);
      ASSERT_TRUE(p);
      std::unique_ptr<TTextService::Image> image = qtService().readImage(
          fixturePath("drawings/bg_gradient.0001.png"));
      p->fillRect(0, 0, 80, 45, TPixel32(255, 255, 255, 255));
      p->drawImage({50.5, 10.25, 60.75, 30.5}, *image);
      p->setFont(font(nullptr, 14, true, false));
      p->flipVertically(90);
      gotHeight  = p->fontHeight();
      gotAdvance = p->horizontalAdvance(L"scène_01: 0007");
      p->setNoPen();
      p->setBrush(TPixel32(100, 100, 100, 140));
      p->drawRect(3, 60, 70, gotHeight);
      p->setPen(TPixel32(255, 255, 255, 255));
      p->drawText(6, 80, L"scène_01: 0007");
      p->setFont(font(L"Helvetica", 11, false, true));
      p->setPen(TPixel32(20, 235, 100, 250));
      p->drawText({4.5, 4.25, 150.5, 40.75}, TTextService::AlignCenter,
                  L"Lorem\nété 日本");
    }
    {
      QPainter p(&img);
      p.fillRect(QRect(0, 0, 80, 45), QColor(255, 255, 255, 255));
      p.drawImage(QRectF(50.5, 10.25, 60.75, 30.5), QImage(path));
      QFont f;
      f.setPixelSize(14);
      f.setBold(true);
      p.setFont(f);
      QTransform transform;
      p.setTransform(transform.translate(0, 90).scale(1, -1), true);
      wantHeight  = p.fontMetrics().height();
      wantAdvance = p.fontMetrics().horizontalAdvance(
          QString::fromStdWString(L"scène_01: 0007"));
      p.setPen(Qt::NoPen);
      p.setBrush(QColor(100, 100, 100, 140));
      p.drawRect(3, 60, 70, wantHeight);
      p.setPen(QColor(255, 255, 255, 255));
      p.drawText(6, 80, QString::fromStdWString(L"scène_01: 0007"));
      QFont g;
      g.setFamily("Helvetica");
      g.setPixelSize(11);
      g.setItalic(true);
      p.setFont(g);
      p.setPen(QColor(20, 235, 100, 250));
      p.drawText(QRectF(4.5, 4.25, 150.5, 40.75), Qt::AlignCenter,
                 QString::fromStdWString(L"Lorem\nété 日本"));
    }
    EXPECT_EQ(wantHeight, gotHeight);
    EXPECT_EQ(wantAdvance, gotAdvance);
    EXPECT_TRUE(sameBytes(ras, img)) << "premultiplied " << premultiplied;
    // and something was drawn
    EXPECT_NE(0, memcmp(ras->getRawData(), before->getRawData(), 160 * 90 * 4));
  }
}

TEST(TextService, TextBoundsAreQFontMetrics) {
  for (int pixels : {13, 20, 26}) {
    TTextService::Font font;
    font.hasFamily = true;
    font.family    = L"Arial";
    font.pixelSize = pixels;
    QFont qfont("Arial");
    qfont.setPixelSize(pixels);
    for (const char *text : {"B1", "Linking 12B to Col 3/A", ""}) {
      const QRect want =
          QFontMetrics(qfont).boundingRect(QString::fromLatin1(text));
      const TTextService::Rect got =
          qtService().textBounds(font, QString(text).toStdWString());
      EXPECT_EQ(want, QRect(got.x, got.y, got.width, got.height)) << text;
    }
  }
}

// Not only its being bold or italic: a family may have a light one, a
// condensed one...
TEST(TextOutlines, ALetterIsOfTheStyleItself) {
  const TTextOutlines::Service *service = TTextOutlines::service();
  ASSERT_TRUE(service);
  const QFontDatabase fonts;
  int looked = 0;
  for (const std::wstring &family : service->families()) {
    const std::vector<std::wstring> styles = service->styles(family);
    if (looked > 40) break;
    for (const std::wstring &style : styles) {
      const QRawFont raw =
          QRawFont::fromFont(fonts.font(QString::fromStdWString(family),
                                        QString::fromStdWString(style), 50));
      const QVector<quint32> glyphs = raw.glyphIndexesForString("R");
      if (glyphs.isEmpty() || !glyphs[0]) continue;
      const QPainterPath wanted = raw.pathForGlyph(glyphs[0]);
      const TTextOutlines::Path path =
          service->font(family, style, 50)->outline(L'R');
      const QString name = QString::fromStdWString(family + L" " + style);
      if (path.isEmpty() || wanted.isEmpty()) {
        EXPECT_EQ(path.isEmpty(), wanted.isEmpty()) << name.toStdString();
        continue;
      }
      EXPECT_EQ(path.elements[0].p.x, wanted.elementAt(0).x)
          << name.toStdString();
      EXPECT_EQ(path.elements[0].p.y, -wanted.elementAt(0).y)
          << name.toStdString();
      ++looked;
    }
  }
  EXPECT_GT(looked, 0);
}

TEST(TextService, ReadImageIsQImages) {
  const TFilePath fp = fixturePath("drawings/bg_gradient.0001.png");
  std::unique_ptr<TTextService::Image> image = qtService().readImage(fp);
  ASSERT_TRUE(image);
  const QImage want(fp.getQString());
  EXPECT_FALSE(want.isNull());
  EXPECT_EQ(want.width(), image->width());
  EXPECT_EQ(want.height(), image->height());
  std::unique_ptr<TTextService::Image> none =
      qtService().readImage(fp.withName("no_such_file"));
  ASSERT_TRUE(none);
  EXPECT_EQ(0, none->width());
  EXPECT_EQ(0, none->height());
}

TEST(TextService, NoPainterOnAnEmptyRaster) {
  EXPECT_FALSE(qtService().paintOn(TRaster32P(), false));
}

// Decision Q18-D: a fixed time and fixed locales. The dates alone are the
// same in every time zone from UTC-11 to UTC+11 at noon UTC, so they are
// pinned; with the time (and the zone's name) they are compared with
// QLocale only.
TEST(TextService, DatesInAFixedLocaleAndTime) {
  const long long noonUtc =
      QDateTime(QDate(2026, 12, 4), QTime(12, 0), Qt::UTC).toMSecsSinceEpoch();
  EXPECT_EQ(L"Friday, December 4, 2026",
            qtService().formatDate(noonUtc, false, "en_US"));
  EXPECT_EQ(L"Freitag, 4. Dezember 2026",
            qtService().formatDate(noonUtc, false, "de_DE"));
  for (const char *name : {"en_US", "de_DE", "ja_JP", "fr_FR"}) {
    const QLocale locale(name);
    const QDateTime at = QDateTime::fromMSecsSinceEpoch(noonUtc);
    EXPECT_EQ(locale.toString(at.date()).toStdWString(),
              qtService().formatDate(noonUtc, false, name));
    EXPECT_EQ(locale.toString(at).toStdWString(),
              qtService().formatDate(noonUtc, true, name));
  }
  // the empty name: the system's locale
  const QDateTime at = QDateTime::fromMSecsSinceEpoch(noonUtc);
  EXPECT_EQ(QLocale::system().toString(at.date()).toStdWString(),
            qtService().formatDate(noonUtc, false, ""));
  EXPECT_EQ(QLocale::system().toString(at).toStdWString(),
            qtService().formatDate(noonUtc, true, ""));
}
