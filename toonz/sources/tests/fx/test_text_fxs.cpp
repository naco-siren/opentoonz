// stdfx's two text effects, Iwa_TextFx and Iwa_TimeCodeFx, pinned before
// step 19f moves them onto the text service (step 19c of
// doc/nexttoonz_core_noqt.md), as the clapperboard was in 18a: each picture
// drawn twice in the same process, by the effect and by a copy of the Qt
// code it ran before (kept below, reading the same parameters), on the same
// tile and render settings; the two must be the same bytes. That holds on
// every machine, whatever its fonts. A first drawing goes to the glyph cache
// (Qt's FreeType engine draws a glyph the first time a little differently,
// 18a).

#include <gtest/gtest.h>

#include "toonzlib_test_env.h"

#include "tdoubleparam.h"
#include "tfx.h"
#include "tmessage.h"
#include "tnotanimatableparam.h"
#include "tparamcontainer.h"
#include "tparamset.h"
#include "traster.h"
#include "trasterfx.h"
#include "ttextservice.h"

#include <QColor>
#include <QFont>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QImage>
#include <QPainter>
#include <QPen>
#include <QString>

#include <climits>
#include <cmath>
#include <string>
#include <vector>

namespace {

// TRasterFx::doCompute is protected: reached through a derived class's
// pointer to member, on the given tile and settings (no render, no cache)
struct DoCompute : TRasterFx {
  static void call(TRasterFx *fx, TTile &tile, double frame,
                   const TRenderSettings &ri) {
    (fx->*(&DoCompute::doCompute))(tile, frame, ri);
  }
};

template <class P>
P *param(TFx *fx, const char *name) {
  P *p = dynamic_cast<P *>(fx->getParams()->getParam(name));
  EXPECT_TRUE(p) << name;
  return p;
}

template <typename RASTER, typename PIXEL>
void refPutImage(const RASTER srcRas, TPoint &pos, QImage &img) {
  for (int j = 0; j < img.height(); j++) {
    int rasY = pos.y + j;
    if (rasY < 0) continue;
    if (srcRas->getLy() <= rasY) break;
    PIXEL *pix  = srcRas->pixels(rasY);
    QRgb *img_p = (QRgb *)img.scanLine(img.height() - j - 1);
    for (int i = 0; i < img.width(); i++, img_p++) {
      int rasX = pos.x + i;
      if (rasX < 0) continue;
      if (srcRas->getLx() <= rasX) break;
      pix[rasX].r = (typename PIXEL::Channel)(
          qRed(*img_p) * (int)PIXEL::maxChannelValue / (int)UCHAR_MAX);
      pix[rasX].g = (typename PIXEL::Channel)(
          qGreen(*img_p) * (int)PIXEL::maxChannelValue / (int)UCHAR_MAX);
      pix[rasX].b = (typename PIXEL::Channel)(
          qBlue(*img_p) * (int)PIXEL::maxChannelValue / (int)UCHAR_MAX);
      pix[rasX].m = (typename PIXEL::Channel)(
          qAlpha(*img_p) * (int)PIXEL::maxChannelValue / (int)UCHAR_MAX);
    }
  }
}

//------------------------------------------------------------------------
//  Iwa_TextFx::doCompute before step 19 (the input text only: the note
//  column's text is drawn the same way)

void refTextFx(TFx *fx, TTile &tile, double frame, const TRenderSettings &ri) {
  QString text =
      QString::fromStdWString(param<TStringParam>(fx, "text")->getValue());
  if (text.isEmpty()) return;

  QFont font;
  font.fromString(
      QString::fromStdWString(param<TFontParam>(fx, "font")->getValue()));

  double fac = sqrt(fabs(ri.m_affine.det()));
  int size   = (int)(fac * std::abs(font.pixelSize()));

  TPoint center = convert(
      fac * param<TPointParam>(fx, "center")->getValue(frame) -
      (tile.m_pos + tile.getRaster()->getCenterD()) +
      TPointD(ri.m_cameraBox.getLx() / 2.0, ri.m_cameraBox.getLy() / 2.0));

  QRect textBoxRect(0, 0,
                    fac * param<TDoubleParam>(fx, "width")->getValue(frame),
                    fac * param<TDoubleParam>(fx, "height")->getValue(frame));
  textBoxRect.moveCenter(QPoint(center.x, center.y));

  Qt::AlignmentFlag hAlignFlag =
      (Qt::AlignmentFlag)param<TIntEnumParam>(fx, "hAlign")->getValue();
  int flag = hAlignFlag | Qt::AlignVCenter | Qt::TextWordWrap;

  QFont tmpFont(font);
  tmpFont.setPixelSize(100);
  QFontMetricsF tmpFm(tmpFont);
  QRectF bbox = tmpFm.boundingRect(textBoxRect, flag, text);

  float ratio = std::min(textBoxRect.width() / bbox.width(),
                         textBoxRect.height() / bbox.height());
  int fontSize = (int)(100.0f * ratio);
  tmpFont.setPixelSize(fontSize);
  tmpFm = QFontMetricsF(tmpFont);
  bbox  = tmpFm.boundingRect(textBoxRect, flag, text);
  bool isInRect;
  if (textBoxRect.width() >= bbox.width() &&
      textBoxRect.height() >= bbox.height())
    isInRect = true;
  else
    isInRect = false;
  while (1) {
    fontSize += (isInRect) ? 1 : -1;
    if (fontSize <= 0) return;
    if (isInRect && fontSize >= size) break;
    tmpFont.setPixelSize(fontSize);
    tmpFm = QFontMetricsF(tmpFont);
    bbox  = tmpFm.boundingRect(textBoxRect, flag, text);
    bool newIsInRect = (textBoxRect.width() >= bbox.width() &&
                        textBoxRect.height() >= bbox.height());
    if (isInRect != newIsInRect) {
      if (isInRect) fontSize--;
      break;
    }
  }
  if (size < fontSize) fontSize = size;

  font.setPixelSize(fontSize);
  tmpFm = QFontMetricsF(font);
  bbox  = tmpFm.boundingRect(textBoxRect, flag, text);

  double lineWidth = 0.1 * (double)fontSize;
  QImage img(bbox.width() + (int)(lineWidth * 4),
             bbox.height() + (int)(lineWidth * 2),
             QImage::Format_ARGB32_Premultiplied);
  img.fill(Qt::transparent);
  bbox.moveCenter(img.rect().center());

  QPainter painter(&img);
  TPixel32 boxColor = param<TPixelParam>(fx, "boxColor")->getValue(frame);
  TPixel32 color    = param<TPixelParam>(fx, "textColor")->getValue(frame);
  if (boxColor.m > 0)
    painter.fillRect(img.rect(), QColor((int)boxColor.r, (int)boxColor.g,
                                        (int)boxColor.b, (int)boxColor.m));
  QPen pen(QColor((int)color.r, (int)color.g, (int)color.b, (int)color.m));
  painter.setPen(pen);
  painter.setFont(font);
  painter.drawText(bbox, flag, text);
  if (param<TBoolParam>(fx, "showBorder")->getValue()) {
    pen.setWidthF(lineWidth);
    pen.setJoinStyle(Qt::MiterJoin);
    painter.setPen(pen);
    painter.drawRect(img.rect().adjusted(lineWidth / 2, lineWidth / 2,
                                         -lineWidth / 2, -lineWidth / 2));
  }
  painter.end();

  TPoint imgRootPos = center - TPoint(img.width() / 2, img.height() / 2);
  tile.getRaster()->clear();
  TRaster32P ras32 = (TRaster32P)tile.getRaster();
  TRaster64P ras64 = (TRaster64P)tile.getRaster();
  if (ras32)
    refPutImage<TRaster32P, TPixel32>(ras32, imgRootPos, img);
  else if (ras64)
    refPutImage<TRaster64P, TPixel64>(ras64, imgRootPos, img);
}

//------------------------------------------------------------------------
//  Iwa_TimeCodeFx::doCompute before step 19

QString refTimeCodeStr(TFx *fx, double frame) {
  int f = (int)frame + param<TIntParam>(fx, "startFrame")->getValue();
  const int type = param<TIntEnumParam>(fx, "displayType")->getValue();
  if (type != 1) {  // not TYPE_FRAME
    QString separator = (type == 0 ? ";" : ":");
    bool neg          = (f < 0);
    f                 = abs(f);
    int fps           = param<TIntParam>(fx, "frameRate")->getValue();
    int hh            = f / (fps * 60 * 60);
    f -= hh * fps * 60 * 60;
    int mm = f / (fps * 60);
    f -= mm * fps * 60;
    int ss = f / fps;
    int ff = f % fps;
    return QString((neg) ? "-" : "") +
           QString::number(hh).rightJustified(2, '0') + separator +
           QString::number(mm).rightJustified(2, '0') + separator +
           QString::number(ss).rightJustified(2, '0') + separator +
           QString::number(ff).rightJustified(2, '0');
  } else {
    f += 1;
    return QString((f < 0) ? "-" : "") +
           QString::number(abs(f)).rightJustified(6, '0');
  }
}

void refTimeCodeFx(TFx *fx, TTile &tile, double frame,
                   const TRenderSettings &ri) {
  double fac   = sqrt(fabs(ri.m_affine.det()));
  int size     = (int)(fac * fabs(param<TDoubleParam>(fx, "size")->getValue(frame)));
  TPoint point = convert(
      fac * param<TPointParam>(fx, "position")->getValue(frame) -
      (tile.m_pos + tile.getRaster()->getCenterD()) +
      TPointD(ri.m_cameraBox.getLx() / 2.0, ri.m_cameraBox.getLy() / 2.0));
#ifdef _WIN32
  QFont font("Arial", size);
#else
  QFont font("Helvetica", size);
#endif
  font.setWeight(QFont::Normal);
  QFontMetrics fm(font);
  QString timeCodeStr = refTimeCodeStr(fx, frame);
  int width           = fm.horizontalAdvance(timeCodeStr);
  int height          = fm.height();
  QImage img(width, height, QImage::Format_ARGB32);
  if (param<TBoolParam>(fx, "showBox")->getValue()) {
    TPixel32 boxColor = param<TPixelParam>(fx, "boxColor")->getValue(frame);
    img.fill(QColor((int)boxColor.r, (int)boxColor.g, (int)boxColor.b,
                    (int)boxColor.m));
  } else
    img.fill(Qt::transparent);
  QPainter painter(&img);
  TPixel32 color = param<TPixelParam>(fx, "textColor")->getValue(frame);
  painter.setPen(
      QColor((int)color.r, (int)color.g, (int)color.b, (int)color.m));
  painter.setFont(font);
  painter.drawText(QPoint(0, fm.ascent()), timeCodeStr);
  painter.end();
  tile.getRaster()->clear();
  TRaster32P ras32 = (TRaster32P)tile.getRaster();
  TRaster64P ras64 = (TRaster64P)tile.getRaster();
  if (ras32)
    refPutImage<TRaster32P, TPixel32>(ras32, point, img);
  else if (ras64)
    refPutImage<TRaster64P, TPixel64>(ras64, point, img);
}

//------------------------------------------------------------------------

bool sameBytes(const TRasterP &a, const TRasterP &b, std::string &where) {
  if (a->getSize() != b->getSize()) {
    where = "sizes differ";
    return false;
  }
  const int bytes = a->getLx() * a->getPixelSize();
  for (int y = 0; y < a->getLy(); ++y)
    if (memcmp(a->getRawData(0, y), b->getRawData(0, y), bytes)) {
      where = "row " + std::to_string(y);
      return false;
    }
  return true;
}

long drawn(const TRasterP &r) {
  long n = 0;
  TRaster32P r32 = r;
  if (!r32) return 1;
  for (int y = 0; y < r32->getLy(); ++y)
    for (int x = 0; x < r32->getLx(); ++x) n += r32->pixels(y)[x].m != 0;
  return n;
}

// The effect and the reference on the same tile and settings, 32 and 64
// bits, twice (the first for the glyph cache)
// how many pictures had something drawn (a text that fits nowhere draws
// nothing)
int g_drawn = 0;

template <class Ref>
void compare(TFx *fx, double frame, const TRenderSettings &ri, Ref ref,
             const std::string &what) {
  for (int bpp : {32, 64}) {
    for (int pass = 0; pass < 2; ++pass) {
      TRasterP got = bpp == 32 ? TRasterP(TRaster32P(320, 240))
                               : TRasterP(TRaster64P(320, 240));
      TRasterP want = got->create();
      TTile gotTile(got, TPointD(-160, -120));
      TTile wantTile(want, TPointD(-160, -120));
      ref(fx, wantTile, frame, ri);
      DoCompute::call(dynamic_cast<TRasterFx *>(fx), gotTile, frame, ri);
      if (pass == 0) continue;
      std::string where;
      EXPECT_TRUE(sameBytes(got, want, where))
          << what << " frame " << frame << " " << bpp << " bits: " << where;
      if (bpp == 32 && drawn(got) > 20) ++g_drawn;
    }
  }
}

std::wstring fontString(const char *family, int pixels, bool bold,
                        bool italic) {
  QFont f(family);
  f.setPixelSize(pixels);
  f.setBold(bold);
  f.setItalic(italic);
  return f.toString().toStdWString();
}

}  // namespace

TEST(TextFxs, TextIsWhatTheQtCodeDrew) {
  TFxP fx = TFx::create("STD_iwa_TextFx");
  ASSERT_TRUE(fx);
  param<TIntEnumParam>(fx.getPointer(), "targetType")->setValue(2);  // INPUT_TEXT
  const std::vector<std::wstring> texts = {
      L"Lorem ipsum", L"Lorem ipsum dolor sit amet, été 日本\nsecond line",
      L"a"};
  const std::vector<std::wstring> fonts = {
      param<TFontParam>(fx.getPointer(), "font")->getValue(),  // the default
      fontString("Helvetica", 40, true, false),
      fontString("Times", 18, false, true)};
  TRenderSettings plain, scaled;
  scaled.m_affine    = TScale(1.5);
  scaled.m_cameraBox = TRectD(0, 0, 200, 120);
  int n  = 0;
  g_drawn = 0;
  for (const std::wstring &text : texts)
    for (const std::wstring &font : fonts)
      for (int align : {0x1, 0x2, 0x4, 0x8}) {  // left, right, centre, justify
        ++n;
        param<TStringParam>(fx.getPointer(), "text")->setValue(text);
        param<TFontParam>(fx.getPointer(), "font")->setValue(font);
        param<TIntEnumParam>(fx.getPointer(), "hAlign")->setValue(align);
        param<TBoolParam>(fx.getPointer(), "showBorder")->setValue(n % 2);
        param<TPixelParam>(fx.getPointer(), "boxColor")
            ->setDefaultValue(n % 3 ? TPixel32(20, 40, 200, 160)
                                    : TPixel32(0, 0, 0, 0));
        param<TPixelParam>(fx.getPointer(), "textColor")
            ->setDefaultValue(TPixel32(250, 200, 10, 255));
        param<TDoubleParam>(fx.getPointer(), "width")
            ->setDefaultValue(80 + 40 * (n % 4));
        param<TDoubleParam>(fx.getPointer(), "height")
            ->setDefaultValue(40 + 20 * (n % 3));
        param<TPointParam>(fx.getPointer(), "center")
            ->setDefaultValue(TPointD(n % 5 * 10 - 20, n % 3 * 8 - 8));
        compare(fx.getPointer(), 3, n % 2 ? plain : scaled, refTextFx,
                "text #" + std::to_string(n));
      }
  EXPECT_GT(g_drawn, n * 3 / 4);
  // scaled to nothing: the font's size comes to 0, which QFont ignores
  TRenderSettings tiny;
  tiny.m_affine = TScale(0.02);
  compare(fx.getPointer(), 3, tiny, refTextFx, "text at 2%");
}

// The font parameter of a new text fx: the default font's description with
// its size made 30 pixels, in QFont::toString()'s format (decision Q19-E).
TEST(TextFxs, TheFontParameterIsQtsDescription) {
  TFxP fx = TFx::create("STD_iwa_TextFx");
  ASSERT_TRUE(fx);
  QFont font;
  font.fromString(QString::fromStdWString(TFontParam::defaultFont()));
  font.setPixelSize(30);
  EXPECT_EQ(param<TFontParam>(fx.getPointer(), "font")->getValue(),
            font.toString().toStdWString());
}

namespace {
std::vector<std::string> g_warnings;
void keep(const TMessage& m) {
  if (m.level == TMessage::Warning) g_warnings.push_back(messagePlainText(m));
}
}  // namespace

// Without a text service (the build without Qt until a program sets one):
// transparent, said once in a render for each of the two; a new text fx
// keeps the default description as it is.
TEST(TextFxs, WithoutAServiceNothingIsDrawnAndSaidOnce) {
  TTextService::Service* service =
      TTextService::setService(TTextService::none());
  g_warnings.clear();
  TMessageSink sink = setMessageSink(&keep);
  for (const char* id : {"STD_iwa_TextFx", "STD_iwa_TimeCodeFx"}) {
    TRasterFxP fx = TFx::create(id);
    ASSERT_TRUE(fx);
    if (std::string(id) == "STD_iwa_TextFx") {
      EXPECT_EQ(param<TFontParam>(fx.getPointer(), "font")->getValue(),
                TFontParam::defaultFont());
    }
    for (int i = 0; i < 2; ++i) {
      TRaster32P ras(64, 48);
      ras->fill(TPixel32::Red);
      TTile tile(ras);
      DoCompute::call(fx.getPointer(), tile, i, TRenderSettings());
      for (int y = 0; y < ras->getLy(); ++y)
        for (int x = 0; x < ras->getLx(); ++x)
          ASSERT_EQ(ras->pixels(y)[x], TPixel32::Transparent) << id;
    }
  }
  setMessageSink(sink);
  TTextService::setService(service);
  EXPECT_EQ(g_warnings.size(), 2u);
}

TEST(TextFxs, TimeCodeIsWhatTheQtCodeDrew) {
  TFxP fx = TFx::create("STD_iwa_TimeCodeFx");
  ASSERT_TRUE(fx);
  TRenderSettings plain, scaled;
  scaled.m_affine    = TScale(0.75);
  scaled.m_cameraBox = TRectD(0, 0, 200, 120);
  int n  = 0;
  g_drawn = 0;
  for (int type : {0, 1, 2})
    for (int start : {0, -30, 100000})
      for (double frame : {0.0, 7.0, 1234.0}) {
        ++n;
        param<TIntEnumParam>(fx.getPointer(), "displayType")->setValue(type);
        param<TIntParam>(fx.getPointer(), "startFrame")->setValue(start);
        param<TIntParam>(fx.getPointer(), "frameRate")->setValue(n % 2 ? 24 : 30);
        param<TBoolParam>(fx.getPointer(), "showBox")->setValue(n % 3 != 0);
        // one of them 0: QFont's own 12 points
        param<TDoubleParam>(fx.getPointer(), "size")
            ->setDefaultValue(n == 5 ? 0 : 10 + n % 4 * 9);
        param<TPointParam>(fx.getPointer(), "position")
            ->setDefaultValue(TPointD(n % 5 * 10 - 40, n % 3 * 8 - 8));
        compare(fx.getPointer(), frame, n % 2 ? plain : scaled, refTimeCodeFx,
                "time code #" + std::to_string(n));
      }
  EXPECT_GT(g_drawn, n * 3 / 4);
}
