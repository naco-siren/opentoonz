// StrokeGenerator's drawing (toonz/strokegeneratorgl.h): the tools' preview
// of the stroke being drawn, with OpenGL. Out of toonzlib's
// strokegenerator.cpp with step 17.1c of doc/nexttoonz_core_noqt.md,
// unchanged but for the generator being a parameter.

#include "toonz/strokegeneratorgl.h"

#include "toonz/strokegenerator.h"
#include "toonz/preferences.h"
#include "tgl.h"

#include <algorithm>

// Reaches the generator's points and what the incremental drawing keeps in
// it (a friend of StrokeGenerator).
class StrokeGeneratorDrawing {
public:
  static void drawFragments(StrokeGenerator &g, int first, int last);
  static void drawLastFragments(StrokeGenerator &g);
  static void drawAllFragments(StrokeGenerator &g);
  static void drawFilledStroke(StrokeGenerator &g);
};

//-------------------------------------------------------------------

void StrokeGeneratorDrawing::drawFragments(StrokeGenerator &g, int first,
                                           int last) {
  if (g.m_points.empty()) return;
  int i                                  = first;
  if (last >= (int)g.m_points.size()) last = g.m_points.size() - 1;
  TThickPoint a;
  TThickPoint b;
  TThickPoint c;
  TPointD v;

  // If drawing a straight line, a stroke can have only two points
  if (g.m_points.size() == 2) {
    a = g.m_points[0];
    b = g.m_points[1];
    if (Preferences::instance()->getShow0ThickLines()) {
      if (a.thick == 0) a.thick = 0.1;
      if (b.thick == 0) b.thick = 0.1;
    }
    // g.m_p0 = g.m_p1 = b;
    v          = a.thick * normalizeOrZero(rotate90(b - a));
    g.m_p0       = a + v;
    g.m_p1       = a - v;
    v          = b.thick * normalizeOrZero(rotate90(b - a));
    TPointD p0 = b + v;
    TPointD p1 = b - v;
    glBegin(GL_POLYGON);
    tglVertex(g.m_p0);
    tglVertex(g.m_p1);
    tglVertex(p1);
    tglVertex(p0);
    glEnd();
    g.m_p0 = p0;
    g.m_p1 = p1;
    glBegin(GL_LINE_STRIP);
    tglVertex(a);
    tglVertex(b);
    glEnd();
    return;
  }

  while (i < last) {
    a = g.m_points[i - 1];
    b = g.m_points[i];
    c = g.m_points[i + 1];
    if (Preferences::instance()->getShow0ThickLines()) {
      if (a.thick == 0) a.thick = 0.1;
      if (b.thick == 0) b.thick = 0.1;
      if (c.thick == 0) c.thick = 0.1;
    }
    if (i - 1 == 0) {
      v    = a.thick * normalizeOrZero(rotate90(b - a));
      g.m_p0 = a + v;
      g.m_p1 = a - v;
    }
    v          = b.thick * normalizeOrZero(rotate90(c - a));
    TPointD p0 = b + v;
    TPointD p1 = b - v;
    glBegin(GL_POLYGON);
    tglVertex(g.m_p0);
    tglVertex(g.m_p1);
    tglVertex(p1);
    tglVertex(p0);
    glEnd();
    g.m_p0 = p0;
    g.m_p1 = p1;

    glBegin(GL_LINE_STRIP);
    tglVertex(a);
    tglVertex(b);
    glEnd();
    i++;
  }
  if (last < 2) return;
  v = g.m_points[last].thick *
      normalizeOrZero(rotate90(g.m_points[last] - g.m_points[last - 1]));
  TPointD p0 = g.m_points[last] + v;
  TPointD p1 = g.m_points[last] - v;
  glBegin(GL_POLYGON);
  tglVertex(g.m_p0);
  tglVertex(g.m_p1);
  tglVertex(p1);
  tglVertex(p0);
  glEnd();
  glBegin(GL_LINE_STRIP);
  tglVertex(g.m_points[last - 1]);
  tglVertex(g.m_points[last]);
  glEnd();
}

//-------------------------------------------------------------------

void StrokeGeneratorDrawing::drawLastFragments(StrokeGenerator &g) {
  if (g.m_points.empty()) return;
  int n          = g.m_points.size();
  int i          = g.m_paintedPointCount;
  const double h = 0.01;

  if (i == 0) {
    TThickPoint a = g.m_points[0];
    if (a.thick >= h) tglDrawDisk(a, a.thick);
    i++;
  }

  drawFragments(g, i, n - 1);

  g.m_paintedPointCount = std::max(0, n - 2);
}

//-------------------------------------------------------------------

void StrokeGeneratorDrawing::drawAllFragments(StrokeGenerator &g) {
  if (g.m_points.empty()) return;

  int n          = g.m_points.size();
  int i          = 0;
  const double h = 0.01;

  TThickPoint a = g.m_points[0];
  if (a.thick >= h) tglDrawDisk(a, a.thick);

  drawFragments(g, 1, n - 1);
  /*
//last fragment
TPointD p0 = c+v;
TPointD p1 = c-v;
glBegin(GL_POLYGON);
tglVertex(g.m_p0);
tglVertex(g.m_p1);
tglVertex(p1);
tglVertex(p0);
glEnd();
*/
  a = g.m_points.back();
  if (a.thick >= h) tglDrawDisk(a, a.thick);
}

//-------------------------------------------------------------------

void StrokeGeneratorDrawing::drawFilledStroke(StrokeGenerator &g) {
  if (g.m_points.size() < 3) {
    drawAllFragments(g);
    return;
  }

  // Enable stencil buffer for overlap handling
  glEnable(GL_STENCIL_TEST);
  glStencilOp(GL_KEEP, GL_KEEP, GL_INVERT);
  glStencilFunc(GL_ALWAYS, 0, 0xFF);

  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  // First pass: fill the stencil buffer
  glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
  glStencilMask(0xFF);
  glClear(GL_STENCIL_BUFFER_BIT);

  glBegin(GL_TRIANGLE_FAN);
  TThickPoint first = g.m_points.front();
  glVertex2d(first.x, first.y);
  for (const TThickPoint &p : g.m_points) {
    glVertex2d(p.x, p.y);
  }
  glVertex2d(first.x, first.y);
  glEnd();

  // Second pass: draw with stencil test
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glStencilFunc(GL_NOTEQUAL, 0, 0xFF);
  glStencilMask(0x00);

  glBegin(GL_TRIANGLE_FAN);
  glVertex2d(first.x, first.y);
  for (const TThickPoint &p : g.m_points) {
    glVertex2d(p.x, p.y);
  }
  glVertex2d(first.x, first.y);
  glEnd();

  glDisable(GL_STENCIL_TEST);
  glDisable(GL_BLEND);

  // Draw endpoints if needed
  if (first.thick > 0.01) {
    tglDrawDisk(first, first.thick);
  }
  TThickPoint last = g.m_points.back();
  if (last.thick > 0.01 &&
      last != first) {  // Avoid double-drawing if first == last
    tglDrawDisk(last, last.thick);
  }
}

//-------------------------------------------------------------------

void drawLastFragments(StrokeGenerator &generator) {
  StrokeGeneratorDrawing::drawLastFragments(generator);
}

void drawAllFragments(StrokeGenerator &generator) {
  StrokeGeneratorDrawing::drawAllFragments(generator);
}

void drawFilledStroke(StrokeGenerator &generator) {
  StrokeGeneratorDrawing::drawFilledStroke(generator);
}
