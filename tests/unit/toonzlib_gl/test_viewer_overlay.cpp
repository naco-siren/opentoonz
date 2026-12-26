// The viewer's overlays (toonz/viewer/vieweroverlay.h) through the OpenGL canvas,
// pixel for pixel what the OpenGL calls of toonz/viewerdraw.cpp drew before
// step 2 of doc/nexttoonz_phase3_canvas.md.
//
// namespace Old is that code, copied from b9d332eef with what it read from
// TApp and the preferences turned into arguments and nothing else changed.
// Both are drawn in the same context, one after the other, so this holds
// whatever the driver. Old is only there to compare with, for no other use;
// it goes when the OpenGL canvas goes (question Q6).

#include <gtest/gtest.h>

#include "tgl.h"
#include "tglcanvasbridge.h"
#include "tofflinegl.h"
#include "traster.h"

#include "toonz/stage.h"
#include "toonz/viewer/vieweroverlay.h"

#include <cmath>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace Old {

void drawCameraMask(const TRect &clipRect, const TRectD &cameraRect,
                    const TPixel32 &maskColor) {
  GLfloat modelView[16];
  glGetFloatv(GL_MODELVIEW_MATRIX, modelView);
  TAffine modelViewAff(modelView[0], modelView[4], modelView[12], modelView[1],
                       modelView[5], modelView[13]);

  TPointD clipCorner[] = {
      modelViewAff.inv() * TPointD(clipRect.x0, clipRect.y0),
      modelViewAff.inv() * TPointD(clipRect.x1, clipRect.y0),
      modelViewAff.inv() * TPointD(clipRect.x1, clipRect.y1),
      modelViewAff.inv() * TPointD(clipRect.x0, clipRect.y1)};

  TRectD bounds;
  bounds.x0 = bounds.x1 = clipCorner[0].x;
  bounds.y0 = bounds.y1 = clipCorner[0].y;
  int i;
  for (i = 1; i < 4; i++) {
    const TPointD &p = clipCorner[i];
    if (p.x < bounds.x0)
      bounds.x0 = p.x;
    else if (p.x > bounds.x1)
      bounds.x1 = p.x;
    if (p.y < bounds.y0)
      bounds.y0 = p.y;
    else if (p.y > bounds.y1)
      bounds.y1 = p.y;
  }

  double mask_r, mask_g, mask_b;
  mask_r = (double)maskColor.r / 255.0;
  mask_g = (double)maskColor.g / 255.0;
  mask_b = (double)maskColor.b / 255.0;
  glColor3d(mask_r, mask_g, mask_b);

  if (cameraRect.overlaps(bounds)) {
    double x0 = cameraRect.x0;
    double y0 = cameraRect.y0;
    double x1 = cameraRect.x1;
    double y1 = cameraRect.y1;

    if (bounds.x0 <= x0) tglFillRect(bounds.x0, bounds.y0, x0, bounds.y1);
    if (x1 <= bounds.x1) tglFillRect(x1, bounds.y0, bounds.x1, bounds.y1);

    if (x0 < bounds.x1 && x1 > bounds.x0) {
      double xa = std::max(x0, bounds.x0);
      double xb = std::min(x1, bounds.x1);
      if (bounds.y0 < y0) tglFillRect(xa, bounds.y0, xb, y0);
      if (y1 < bounds.y1) tglFillRect(xa, y1, xb, bounds.y1);
    }
  } else {
    tglFillRect(bounds);
  }
}

inline int findLowerIndex(double x, double step) {
  int index;
  double istep = 1 / step;
  if (x >= 0)
    index = tfloor(x * istep);
  else
    index = -tceil(-x * istep);
  return index;
}

inline int findUpperIndex(double x, double step) {
  return -findLowerIndex(-x, step);
}

void drawGuides(const TRectD &r, double sc, const std::vector<double> &hr,
                const std::vector<double> &vr) {
  double step  = 10;
  double absSc = std::abs(sc);
  if (absSc * step < 4)
    while (absSc * step < 4) step *= 5;
  else if (absSc * step > 20)
    while (absSc * step > 20) step *= 0.2;

  int i0 = findLowerIndex(r.x0, step);
  int i1 = findUpperIndex(r.x1, step);

  int j0 = findLowerIndex(r.y0, step);
  int j1 = findUpperIndex(r.y1, step);

  double x0 = i0 * step;
  double x1 = i1 * step;
  double y0 = j0 * step;
  double y1 = j1 * step;

  glColor3d(0.7, 0.7, 0.7);
  glLineStipple(1, 0xAAAA);
  glEnable(GL_LINE_STIPPLE);

  glBegin(GL_LINES);
  for (double x : hr) {
    glVertex2d(x, y0);
    glVertex2d(x, y1);
  }
  for (double y : vr) {
    glVertex2d(x0, y);
    glVertex2d(x1, y);
  }
  glEnd();
  glDisable(GL_LINE_STIPPLE);
}

void drawColorcard(const TRectD &rect, const TPixel32 &color) {
  tglColor(color);
  tglFillRect(rect);
}

struct SafeSize {
  double w, h;
  int r, g, b;
};

void drawSafeArea(const TRectD &rect, const std::vector<SafeSize> &sizeList) {
  glColor3d(1.0, 0.0, 0.0);
  glLineStipple(1, 0xCCCC);
  glEnable(GL_LINE_STIPPLE);

  double ux = 0.5 * rect.getLx();
  double uy = 0.5 * rect.getLy();

  for (const SafeSize &curSize : sizeList) {
    tglColor(TPixel(curSize.r, curSize.g, curSize.b));

    double fx = 0.01 * curSize.w;
    double fy = 0.01 * curSize.h;

    tglDrawRect(-ux * fx, -uy * fy, ux * fx, uy * fy);
  }

  glDisable(GL_LINE_STIPPLE);
}

void drawCameraGuide(const TRectD &rect) {
  if (rect.isEmpty()) return;
  glPushAttrib(GL_CURRENT_BIT | GL_LINE_BIT | GL_ENABLE_BIT);
  glColor3d(0.0, 0.8, 1.0);
  glLineStipple(1, 0xF0F0);
  glEnable(GL_LINE_STIPPLE);
  tglDrawRect(rect);
  glPopAttrib();
}

void drawBorder(const TRectD &rect, double pixelSize) {
  glBegin(GL_LINE_STRIP);
  glVertex2d(rect.x0, rect.y0);
  glVertex2d(rect.x0, rect.y1 - pixelSize);
  glVertex2d(rect.x1 - pixelSize, rect.y1 - pixelSize);
  glVertex2d(rect.x1 - pixelSize, rect.y0);
  glVertex2d(rect.x0, rect.y0);
  glEnd();
}

void drawCamera(const TRectD &rect, bool cameraRef, double pixelSize, const std::string &name,
                const TRectD &subCamera) {
  if (cameraRef) {
    glColor3d(1.0, 0.0, 1.0);
    glLineStipple(1, 0xFFFC);
  } else {
    glColor3d(1.0, 0.0, 0.0);
    glLineStipple(1, 0xCCCC);
  }
  glEnable(GL_LINE_STIPPLE);

  // bordo
  drawBorder(rect, pixelSize);

  // croce al centro
  double dx = 0.05 * rect.getP00().x;
  double dy = 0.05 * rect.getP00().y;
  tglDrawSegment(TPointD(-dx, -dy), TPointD(dx, dy));
  tglDrawSegment(TPointD(-dx, dy), TPointD(dx, -dy));

  glDisable(GL_LINE_STIPPLE);

  // nome della camera
  TPointD pos = rect.getP01() + TPointD(0, 4);
  glPushMatrix();
  glTranslated(pos.x, pos.y, 0);
  glScaled(2, 2, 2);
  tglDrawText(TPointD(), name);
  glPopMatrix();

  // draw preview sub-camera
  if (!subCamera.isEmpty()) {
    glLineStipple(1, 0xCCCC);
    glEnable(GL_LINE_STIPPLE);

    glColor3d(1.0, 0.0, 1.0);
    drawBorder(subCamera, pixelSize);
    glDisable(GL_LINE_STIPPLE);
  }
}

void drawFieldGuide(int n, double ar) {
  double f = 1;  // controlla (indirettamente) la grandezza delle scritte

  if (n < 4) n = 4;
  double lx    = 0.5 * n / f * Stage::inch;  // 320;
  double ly    = lx / ar;
  glPushMatrix();
  glScaled(f, f, 1);
  double ux = lx / n;
  double uy = ly / n;
  glColor3d(.4, .4, .4);
  glBegin(GL_LINES);
  int i;
  for (i = -n; i <= n; i++) {
    glVertex2d(i * ux, -n * uy);
    glVertex2d(i * ux, n * uy);
    glVertex2d(-n * ux, i * uy);
    glVertex2d(n * ux, i * uy);
  }
  glVertex2d(-n * ux, -n * uy);
  glVertex2d(n * ux, n * uy);
  glVertex2d(-n * ux, n * uy);
  glVertex2d(n * ux, -n * uy);
  glEnd();
  for (i = 1; i <= n; i++) {
    TPointD delta = 0.03 * TPointD(ux, uy);
    std::string s = std::to_string(i);
    tglDrawText(TPointD(0, i * uy) + delta, s);
    tglDrawText(TPointD(0, -i * uy) + delta, s);
    tglDrawText(TPointD(-i * ux, 0) + delta, s);
    tglDrawText(TPointD(i * ux, 0) + delta, s);
  }
  glPopMatrix();
}

void drawDisk(const TPixel32 &tableColor, const TPixel32 &bgColor) {
  GLuint id = glGenLists(1);
  std::vector<TPointD> sinCosTable;
  {
    int n = 120;
    sinCosTable.resize(n);
    int i;
    for (i = 0; i < n; i++) {
      double ang       = 2 * 3.1415293 * i / n;
      sinCosTable[i].x = cos(ang);
      sinCosTable[i].y = sin(ang);
    }
  }
  double r = 10 * Stage::inch;
  glNewList(id, GL_COMPILE);
  glBegin(GL_POLYGON);
  int i;
  int n = 120;
  for (i = 0; i < n; i++) tglVertex(r * sinCosTable[i]);
  glEnd();

  glColor3d(0, 0, 0);
  glBegin(GL_LINE_STRIP);
  for (i = 0; i < n; i++) tglVertex(r * sinCosTable[i]);
  tglVertex(r * sinCosTable[0]);
  glEnd();

  tglColor(bgColor);

  r *= 0.9;
  int m = 13;
  glBegin(GL_POLYGON);
  for (i = n - m; i < n; i++) tglVertex(r * sinCosTable[i]);
  for (i = 0; i <= m; i++) tglVertex(r * sinCosTable[i]);
  for (i = n / 2 - m; i <= n / 2 + m; i++) tglVertex(r * sinCosTable[i]);
  glEnd();

  // per non lasciare il colore corrente con il matte a zero
  glColor4d(0, 0, 0, 1);

  glEndList();
  glColor3ub(tableColor.r, tableColor.g, tableColor.b);
  glCallList(id);
  glDeleteLists(id, 1);
}

// From SceneViewer (toonz/sceneviewer.cpp of 3f5372983): the level's box, with
// ToolUtils::fillRect(); the frame around a preview that is not ready;
// drawSpline(); the locator's cross; the text of drawViewerIndicators().
void drawLevelBox(const TRectD &rect, const TPixel32 &color) {
  tglColor(color);
  glBegin(GL_QUADS);
  tglVertex(rect.getP00());
  tglVertex(rect.getP01());
  tglVertex(rect.getP11());
  tglVertex(rect.getP10());
  tglVertex(rect.getP00());
  glEnd();
}

void drawPreviewPending(const TRectD &frameRect) {
  glColor3d(1, 0, 0);

  tglDrawRect(frameRect);
  tglDrawRect(frameRect.enlarge(5));
}

void drawSpline(const std::vector<TPointD> &line,
                const std::vector<TPointD> &points, bool isSpline,
                const TAffine &centre, double devPixRatio) {
  if (isSpline) {
    glColor3d(1.0, 0.5, 0);
    glLineStipple(1, 0x18FF);
  } else {
    glLineStipple(1, 0xCCCC);
    glColor3d(1, 0, 1);
  }

  glEnable(GL_LINE_STIPPLE);
  glBegin(GL_LINE_STRIP);
  for (const TPointD &p : line) tglVertex(p);
  glEnd();
  glDisable(GL_LINE_STIPPLE);
  for (int i = 0; i < (int)points.size(); i++)
    tglDrawText(points[i], std::to_string(i).c_str());

  glPushMatrix();
  tglMultMatrix(centre);
  tglDrawDisk(TPointD(), sqrt(tglGetPixelSize2()) * devPixRatio * 5);
  glPopMatrix();
}

void drawLocatorCross() {
  glColor3d(1.0, 0.0, 0.0);
  tglDrawSegment(TPointD(-4, 0), TPointD(5, 0));
  tglDrawSegment(TPointD(0, -4), TPointD(0, 5));
}

void drawIndicators(int width, int height, double devPixRatio,
                    const std::vector<std::string> &checkTexts) {
  double x0 = -(width - 1) / (2.0 * devPixRatio) + 15.0;
  double y0 = (height - 1) / (2.0 * devPixRatio) - 25.0;

  glPushMatrix();
  glScaled(2 * devPixRatio, 2 * devPixRatio, 2 * devPixRatio);
  glColor3d(1.0, 0.0, 0.0);
  for (int i = 0; i < (int)checkTexts.size(); i++) {
    double y = (y0 / 2) - (i * 10);
    tglDrawText(TPointD((x0 / 2), y), checkTexts[i]);
  }
  glPopMatrix();
}

}  // namespace Old

namespace {

const int kWidth = 420, kHeight = 300;

// As the desktop's (toonz/viewerdraw.cpp).
void glText(TCanvas &, const TPointD &pos, double scale,
            const std::string &text, const TCanvasColor &c) {
  glColor4f(c.r, c.g, c.b, c.a);
  glPushMatrix();
  glTranslated(pos.x, pos.y, 0);
  glScaled(scale, scale, scale);
  tglDrawText(TPointD(), text);
  glPopMatrix();
}

struct View {
  const char *name;
  TAffine aff;  // from the camera's (or the table's) space to the viewer
};

// Where the viewer puts things: about its centre, an eighth of a pixel off
// (SceneViewer::resizeGL()), zoomed, turned and mirrored.
std::vector<View> views() {
  const TAffine centre =
      TTranslation(0.375, 0.375) * TTranslation(kWidth / 2, kHeight / 2);
  return {
      {"small", centre * TScale(0.2)},
      {"fit", centre * TTranslation(13.3, -7.7) * TScale(0.4137)},
      {"large", centre * TTranslation(-200, 130) * TScale(3.7)},
      {"turned", centre * TRotation(33.3) * TScale(0.31)},
      {"mirrored", centre * TRotation(-12) * TScale(-0.35, 0.35)},
      {"dpi", centre * TScale(0.4, 0.23)},
      {"away", centre * TTranslation(3000, 100) * TScale(0.5)},
  };
}

// One context for the whole program, as making one takes longer than
// drawing, or \p fresh ones: a driver may start with other line state than
// a frame leaves behind.
TOfflineGL &offline() {
  static TOfflineGL *gl = new TOfflineGL(TDimension(kWidth, kHeight));
  return *gl;
}

TRaster32P draw(const TAffine &aff, bool smooth, bool fresh,
                const std::function<void()> &content) {
  std::unique_ptr<TOfflineGL> own;
  if (fresh) own.reset(new TOfflineGL(TDimension(kWidth, kHeight)));
  TOfflineGL &gl = fresh ? *own : offline();
  gl.makeCurrent();
  gl.initMatrix();
  gl.clear(TPixel32(200, 210, 190, 255));
  glClearStencil(0);
  glClear(GL_STENCIL_BUFFER_BIT);
  glPushAttrib(GL_ALL_ATTRIB_BITS);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  if (smooth)
    tglEnableLineSmooth(true);
  else
    glDisable(GL_LINE_SMOOTH);
  glMatrixMode(GL_MODELVIEW);
  glPushMatrix();
  tglMultMatrix(aff);
  content();
  glPopMatrix();
  glPopAttrib();
  EXPECT_EQ(glGetError(), (GLenum)GL_NO_ERROR);
  const TRaster32P picture = gl.getRaster()->clone();
  gl.doneCurrent();
  return picture;
}

int differing(const TRaster32P &a, const TRaster32P &b) {
  int count = 0;
  for (int y = 0; y < a->getLy(); ++y)
    for (int x = 0; x < a->getLx(); ++x)
      if (a->pixels(y)[x] != b->pixels(y)[x]) ++count;
  return count;
}

// The first pixel that differs, and what it holds in each.
std::string where(const TRaster32P &a, const TRaster32P &b) {
  std::ostringstream s;
  for (int y = 0; y < a->getLy(); ++y)
    for (int x = 0; x < a->getLx(); ++x) {
      const TPixel32 p = a->pixels(y)[x], q = b->pixels(y)[x];
      if (p == q) continue;
      s << "at " << x << ", " << y << ": " << (int)p.r << " " << (int)p.g << " "
        << (int)p.b << " " << (int)p.m << " before, " << (int)q.r << " "
        << (int)q.g << " " << (int)q.b << " " << (int)q.m << " now";
      return s.str();
    }
  return s.str();
}

int drawn(const TRaster32P &a) {
  int count = 0;
  for (int y = 0; y < a->getLy(); ++y)
    for (int x = 0; x < a->getLx(); ++x)
      if (a->pixels(y)[x] != a->pixels(0)[0]) ++count;
  return count;
}

// Draws both in every view, twice each: the second time the line state is
// what the first left, as in a viewer that draws frame after frame.
void compare(const std::function<void()> &old,
             const std::function<void(TCanvas &)> &now, bool fresh = false) {
  int drawnSomewhere = 0;
  for (const View &view : views())
    for (bool smooth : {false, true}) {
      SCOPED_TRACE(std::string(view.name) + (smooth ? ", smooth" : ""));
      const TRaster32P before = 
          draw(view.aff, smooth, fresh, [&] { old(), old(); });
      const TRaster32P after  = draw(view.aff, smooth, fresh, [&] {
        for (int i = 0; i < 2; ++i) {
          TLegacyGlCanvas legacy;
          now(legacy.canvas());
        }
      });
      EXPECT_EQ(differing(before, after), 0) << where(before, after);
      drawnSomewhere += drawn(before);
    }
  EXPECT_GT(drawnSomewhere, 0) << "nothing was drawn to compare";
}

const TRectD kCamera(-480, -270, 480, 270);
const TRect kViewer(0, 0, kWidth, kHeight);

}  // namespace

using namespace ViewerOverlay;

TEST(ViewerOverlayGl, Table) {
  for (const TPixel32 &back : {TPixel32(80, 80, 80), TPixel32::Black})
    compare([&] { Old::drawDisk(TPixel32(255, 253, 230), back); },
            [&](TCanvas &c) { drawTable(c, TPixel32(255, 253, 230), back); });
}

TEST(ViewerOverlayGl, ColorCard) {
  for (const TPixel32 &color :
       {TPixel32(255, 255, 255), TPixel32(0, 120, 0, 1),
        TPixel32(9, 99, 200, 90)})
    compare([&] { Old::drawColorcard(kCamera, color); },
            [&](TCanvas &c) { drawColorCard(c, kCamera, color); });
}

TEST(ViewerOverlayGl, CameraBoxAndName) {
  const TRectD sub(-100.5, -40.25, 220.75, 180);
  for (double pixelSize : {0.5, 2.417, 5.0})
    for (CameraLine line : {CameraLine::Dashed, CameraLine::Reference})
      for (bool withSub : {false, true})
        compare(
            [&] {
              Old::drawCamera(kCamera, line == CameraLine::Reference,
                              pixelSize, "Camera1", withSub ? sub : TRectD());
            },
            [&](TCanvas &c) {
              drawCameraBox(c, kCamera, pixelSize, line);
              drawCameraName(c, kCamera, "Camera1", line, glText);
              if (withSub) drawSubCamera(c, sub, pixelSize);
            });
}

TEST(ViewerOverlayGl, SafeAreas) {
  compare(
      [] {
        Old::drawSafeArea(kCamera, {{80, 80, 255, 0, 0}, {90, 92.5, 0, 90, 255}});
      },
      [](TCanvas &c) {
        drawSafeAreas(c, kCamera, {{80, 80, TPixel32(255, 0, 0)},
                                   {90, 92.5, TPixel32(0, 90, 255)}});
      });
}

TEST(ViewerOverlayGl, CameraGuide) {
  const TRectD rect(-360, -270, 360, 270);
  compare([&] { Old::drawCameraGuide(rect); },
          [&](TCanvas &c) { drawCameraGuide(c, rect); });
}

TEST(ViewerOverlayGl, CameraMask) {
  compare(
      [] { Old::drawCameraMask(kViewer, kCamera, TPixel32(64, 65, 66)); },
      [](TCanvas &c) {
        drawCameraMask(c, convert(kViewer), kCamera, TPixel32(64, 65, 66));
      });
}

TEST(ViewerOverlayGl, Guides) {
  const std::vector<double> xs = {-120, 0, 77.7}, ys = {33.3, -200};
  const TRectD visible(-533.2, -391.7, 540.1, 388);
  for (double scale : {0.01, 0.137, -0.35, 1.0, 9.0})
    compare([&] { Old::drawGuides(visible, scale, xs, ys); },
            [&](TCanvas &c) {
              Guides guides;
              guides.xs = xs, guides.ys = ys;
              drawGuides(c, visible, scale, guides);
            });
}

TEST(ViewerOverlayGl, FieldGuide) {
  for (int size : {2, 12})
    compare([&] { Old::drawFieldGuide(size, 1.38); },
            [&](TCanvas &c) { drawFieldGuide(c, size, 1.38, glText); });
}

TEST(ViewerOverlayGl, LevelBox) {
  for (const TPixel32 &color : {TPixel32(255, 255, 255), TPixel32(9, 99, 200, 90)})
    compare([&] { Old::drawLevelBox(TRectD(-310.5, -200, 299, 187.25), color); },
            [&](TCanvas &c) {
              drawLevelBox(c, TRectD(-310.5, -200, 299, 187.25), color);
            });
}

TEST(ViewerOverlayGl, PreviewPending) {
  compare([] { Old::drawPreviewPending(kCamera); },
          [](TCanvas &c) { drawPreviewPending(c, kCamera); });
}

TEST(ViewerOverlayGl, MotionPath) {
  std::vector<TPointD> curve;
  for (int i = 0; i < 90; ++i)
    curve.push_back(TPointD(-300 + 7.1 * i, 150 * std::sin(0.09 * i)));
  const std::vector<TPointD> points = {curve[0], curve[33], curve[89]};
  const TAffine centre = TTranslation(33.3, -21) * TRotation(17) * TScale(1.3);
  for (bool selected : {false, true})
    for (double devPixRatio : {1.0, 1.5, 2.0})
      compare(
          [&] { Old::drawSpline(curve, points, selected, centre, devPixRatio); },
          [&](TCanvas &c) {
            MotionPath path;
            path.line = curve, path.points = points;
            path.selected = selected, path.hasCentre = true;
            path.centre = centre, path.centreRadius = 5 * devPixRatio;
            drawMotionPath(c, path, glText);
          });
}

TEST(ViewerOverlayGl, LocatorCross) {
  compare([] { Old::drawLocatorCross(); },
          [](TCanvas &c) { drawLocatorCross(c); });
}

TEST(ViewerOverlayGl, Status) {
  const std::vector<std::string> lines = {"FROZEN", "Ink Check"};
  for (double dpr : {1.0, 1.25, 2.0})
    compare([&] { Old::drawIndicators(kWidth, kHeight, dpr, lines); },
            [&](TCanvas &c) {
              drawStatus(c,
                         TPointD(-(kWidth - 1) / 2.0 + 15 * dpr,
                                 (kHeight - 1) / 2.0 - 25 * dpr),
                         2 * dpr, lines, glText);
            });
}

// All of them in one picture, in the viewer's order: what one leaves in the
// line state must not move the dashes of the next.
TEST(ViewerOverlayGl, AllTogether) {
  Guides guides;
  guides.xs = {40}, guides.ys = {-60, 10};
  const TRectD visible(-600, -400, 600, 400);
  const auto old = [&] {
    Old::drawDisk(TPixel32(255, 253, 230), TPixel32(80, 80, 80));
    Old::drawColorcard(kCamera, TPixel32(250, 250, 240));
    Old::drawFieldGuide(12, 1.38);
    Old::drawGuides(visible, 0.4, guides.xs, guides.ys);
    Old::drawCamera(kCamera, false, 2.4, "Camera1", TRectD());
    Old::drawSafeArea(kCamera, {{80, 80, 255, 0, 0}, {90, 90, 255, 0, 0}});
    Old::drawCameraGuide(TRectD(-360, -270, 360, 270));
  };
  const auto now = [&](TCanvas &c) {
    drawTable(c, TPixel32(255, 253, 230), TPixel32(80, 80, 80));
    drawColorCard(c, kCamera, TPixel32(250, 250, 240));
    drawFieldGuide(c, 12, 1.38, glText);
    drawGuides(c, visible, 0.4, guides);
    drawCameraBox(c, kCamera, 2.4, CameraLine::Dashed);
    drawCameraName(c, kCamera, "Camera1", CameraLine::Dashed, glText);
    drawSafeAreas(c, kCamera, {{80, 80, TPixel32::Red},
                               {90, 90, TPixel32::Red}});
    drawCameraGuide(c, TRectD(-360, -270, 360, 270));
  };
  compare(old, now);
  compare(old, now, true);
}
