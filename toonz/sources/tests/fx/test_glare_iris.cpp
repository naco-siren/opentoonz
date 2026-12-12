// The glare fx's drawn iris against the Qt code that drew it before step 19f
// of doc/nexttoonz_core_noqt.md moved it onto the text service's painter, as
// test_text_fxs.cpp does for the text fxs: both in the same process, in the
// fx's "Iris" mode (which shows the iris on the tile), for every shape,
// look, several symmetries, sizes, gears and seeds; the same bytes. And
// without a service: nothing, said once in a render; an iris from the Iris
// port still works, since nothing is drawn for it.

#include <gtest/gtest.h>

#include "toonzlib_test_env.h"

#include "tdoubleparam.h"
#include "tfx.h"
#include "tmessage.h"
#include "tnotanimatableparam.h"
#include "tparamcontainer.h"
#include "traster.h"
#include "trasterfx.h"
#include "trop.h"
#include "ttextservice.h"
#include "ttile.h"

#include <QImage>
#include <QPainter>

#include <cassert>
#include <cmath>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace {

// TRasterFx::doCompute is protected (see test_text_fxs.cpp)
struct DoCompute : TRasterFx {
  static void call(TRasterFx *fx, TTile &tile, double frame,
                   const TRenderSettings &ri) {
    (fx->*(&DoCompute::doCompute))(tile, frame, ri);
  }
};

// Iwa_GlareFx::drawPresetIris() as it was at 68d5a505c, its parameters'
// values given
void refPresetIris(TRaster32P irisRas, double irisSize, int irisMode,
                   int appearanceValue, double symmetryValue, double edges,
                   int seed) {
  QImage img(irisRas->getLx(), irisRas->getLy(),
             QImage::Format_ARGB32_Premultiplied);
  img.fill(Qt::black);
  QPainter painter(&img);
  painter.setRenderHint(QPainter::Antialiasing, true);
  painter.translate(
      QPointF((float)irisRas->getLx() / 2.0, (float)irisRas->getLy() / 2.0));
  painter.scale(irisSize, irisSize);
  // shrink a bit
  painter.scale(0.9, 0.9);

  QPen pen(Qt::white);
  double lineWidthRatio = 0.0;
  int appearance = appearanceValue;
  if (appearance == 3) {
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
  } else {
    assert(appearance >= 0 && appearance <= 2);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::MiterJoin);
    double ratio[3] = {0.05, 0.1, 0.2};
    lineWidthRatio  = ratio[appearance];
    pen.setWidthF(lineWidthRatio);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
  }

  double symmetry = symmetryValue;

  switch (irisMode) {
  case 1:
    painter.scale(1.0, symmetry);
    painter.drawRect(QRectF(-1.0, -1.0, 2.0, 2.0));
    break;
  case 2: {
    QPointF p(1.0 - 0.5 * symmetry, symmetry * std::sqrt(3) * 0.5);
    const QPointF points[6] = {-p, QPointF(-1.0, 0.0), QPointF(-p.x(), p.y()),
                               p,  QPointF(1.0, 0.0),  QPointF(p.x(), -p.y())};
    if (appearance != 3) {
      if (symmetry < 1.0) {
        painter.drawPolyline(points, 3);
        painter.drawPolyline(&points[3], 3);
      }
      pen.setWidthF(lineWidthRatio * symmetry);
      painter.setPen(pen);
    }
    painter.drawPolygon(points, 6);
    if (appearance != 3 && symmetry < 1.0) {
      pen.setColor(Qt::black);
      painter.setPen(pen);
      painter.setBrush(Qt::NoBrush);
      painter.drawRect(
          QRectF(-1.2, -p.y() - symmetry, 2.4, (p.y() + symmetry) * 2.0));
    }
  } break;
  case 3: {
    double u = (2 + std::sqrt(2) * (1 - symmetry)) / (2 * std::sqrt(2) + 2);
    double v = (2 + std::sqrt(2) * (1 + symmetry)) / (2 * std::sqrt(2) + 2);
    const QPointF points[8] = {QPointF(u, v),  QPointF(v, u),   QPointF(v, -u),
                               QPointF(u, -v), QPointF(-u, -v), QPointF(-v, -u),
                               QPointF(-v, u), QPointF(-u, v)};
    if (appearance != 3) {
      if (symmetry < 1.0) {
        painter.drawLine(points[0], points[1]);
        painter.drawLine(points[2], points[3]);
        painter.drawLine(points[4], points[5]);
        painter.drawLine(points[6], points[7]);
      }
      pen.setWidthF(lineWidthRatio * symmetry);
      painter.setPen(pen);
    }
    painter.drawPolygon(points, 8);
    if (appearance != 3 && symmetry < 1.0) {
      pen.setColor(Qt::black);
      painter.setPen(pen);
      painter.setBrush(Qt::NoBrush);
      painter.drawRect(QRectF(-v - symmetry, -v - symmetry,
                              (v + symmetry) * 2.0, (v + symmetry) * 2.0));
    }
  } break;
  case 4: {
    int edgeCount   = (int)std::round(edges);
    QPointF* points = new QPointF[edgeCount * 2];
    std::vector<double> thickness;
    double angleUnit = M_PI / (double)edgeCount;
    std::mt19937_64 mt;
    mt.seed(seed);
    std::uniform_real_distribution<> random_plusminus1(-1.0, 1.0);
    std::uniform_real_distribution<> random_thickness(symmetry * lineWidthRatio,
                                                      lineWidthRatio);
    for (int e = 0; e < edgeCount; e++) {
      double baseAngle = angleUnit * e * 2.0;
      double theta =
          baseAngle + random_plusminus1(mt) * angleUnit * (1.0 - symmetry);
      points[e * 2] = QPointF(std::cos(theta), std::sin(theta));
      thickness.push_back(random_thickness(mt));
      baseAngle += angleUnit;
      theta = baseAngle + random_plusminus1(mt) * angleUnit * (1.0 - symmetry);
      points[e * 2 + 1] = QPointF(0.5 * std::cos(theta), 0.5 * std::sin(theta));
      thickness.push_back(random_thickness(mt));
    }

    if (appearance != 3) {
      for (int v = 0; v < edgeCount * 2; v++) {
        int next_v = (v == edgeCount * 2 - 1) ? 0 : v + 1;
        pen.setWidthF(thickness.at(v));
        painter.setPen(pen);
        painter.drawLine(points[v], points[next_v]);
      }
    } else {
      painter.drawPolygon(points, edgeCount * 2);
    }
    delete[] points;
  } break;
  default:
    break;
  }

  for (int j = 0; j < img.height(); j++) {
    TPixel32* pix = irisRas->pixels(j);
    QRgb* img_p   = (QRgb*)img.scanLine(img.height() - j - 1);
    for (int i = 0; i < img.width(); i++, img_p++, pix++) {
      pix->r = (unsigned char)(qRed(*img_p));
      pix->g = (unsigned char)(qGreen(*img_p));
      pix->b = (unsigned char)(qBlue(*img_p));
      pix->m = (unsigned char)(qAlpha(*img_p));
    }
  }
}

void set(TRasterFx *fx, const char *name, double value) {
  TParam *param = fx->getParams()->getParam(name);
  if (auto *d = dynamic_cast<TDoubleParam *>(param))
    d->setDefaultValue(value);
  else if (auto *e = dynamic_cast<TIntEnumParam *>(param))
    e->setValue((int)value);
  else if (auto *i = dynamic_cast<TIntParam *>(param))
    i->setValue((int)value);
  else
    ADD_FAILURE() << name;
}

TRaster32P tileRaster() {
  TRaster32P ras(160, 120);
  ras->fill(TPixel32(10, 60, 90, 255));
  return ras;
}

std::vector<std::string> g_warnings;
void keep(const TMessage &m) {
  if (m.level == TMessage::Warning) g_warnings.push_back(messagePlainText(m));
}

}  // namespace

TEST(GlareIris, IsWhatTheQtCodeDrew) {
  TRasterFxP fx = TFx::create("STD_iwa_GlareFx");
  ASSERT_TRUE(fx);
  set(fx.getPointer(), "renderMode", 2);  // Iris
  int n = 0, drawn = 0;
  for (int shape : {1, 2, 3, 4})
    for (int look : {0, 1, 2, 3})
      for (double symmetry : {1.0, 0.6, 0.15})
        for (double size : {100.0, 333.0, 12.0}) {
          ++n;
          const double scale = 0.2 + 0.1 * (n % 3);
          const int edges = 3 + n % 11, seed = n * 37;
          set(fx.getPointer(), "irisMode", shape);
          set(fx.getPointer(), "irisAppearance", look);
          set(fx.getPointer(), "irisSymmetry", symmetry);
          set(fx.getPointer(), "size", size);
          set(fx.getPointer(), "irisScale", scale);
          set(fx.getPointer(), "irisGearEdgeCount", edges);
          set(fx.getPointer(), "irisRandomSeed", seed);

          TRenderSettings ri;
          TRaster32P ras = tileRaster(), ref = tileRaster();
          TTile tile(ras);
          DoCompute::call(fx.getPointer(), tile, 0, ri);

          // as doCompute() in the Iris mode
          const double irisSize = size * scale;
          const int dim         = int(std::ceil(irisSize) * 2.0);
          TRaster32P iris(dim, dim);
          refPresetIris(iris, irisSize, shape, look, symmetry, edges, seed);
          TRop::quickPut(ref, iris,
                         TTranslation((ref->getLx() - dim) * 0.5,
                                      (ref->getLy() - dim) * 0.5));
          long differ = 0, changed = 0;
          const TRaster32P empty = tileRaster();
          for (int y = 0; y < ref->getLy(); ++y)
            for (int x = 0; x < ref->getLx(); ++x) {
              differ += ras->pixels(y)[x] != ref->pixels(y)[x];
              changed += ref->pixels(y)[x] != empty->pixels(y)[x];
            }
          EXPECT_EQ(differ, 0)
              << "shape " << shape << " look " << look << " symmetry "
              << symmetry << " size " << size;
          drawn += changed > 0;
        }
  EXPECT_EQ(drawn, n);
}

TEST(GlareIris, WithoutAServiceNothingIsDrawnAndSaidOnce) {
  TRasterFxP fx = TFx::create("STD_iwa_GlareFx");
  ASSERT_TRUE(fx);
  set(fx.getPointer(), "renderMode", 2);
  set(fx.getPointer(), "irisMode", 1);
  g_warnings.clear();
  TMessageSink sink              = setMessageSink(&keep);
  TTextService::Service *service = TTextService::setService(TTextService::none());
  TRaster32P ras = tileRaster();
  TTile tile(ras);
  DoCompute::call(fx.getPointer(), tile, 0, TRenderSettings());
  DoCompute::call(fx.getPointer(), tile, 1, TRenderSettings());
  TTextService::setService(service);
  setMessageSink(sink);
  for (int y = 0; y < ras->getLy(); ++y)
    for (int x = 0; x < ras->getLx(); ++x)
      ASSERT_EQ(ras->pixels(y)[x], TPixel32::Transparent);
  ASSERT_EQ(g_warnings.size(), 1u);
  EXPECT_NE(g_warnings[0].find("glare"), std::string::npos) << g_warnings[0];
}
