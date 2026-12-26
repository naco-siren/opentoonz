#include "toonz/viewer/viewer3d.h"

#include "tcanvasutil.h"

#include "toonz/stage.h"
#include "toonz/stage2.h"

#include <algorithm>
#include <cmath>

using Stage::bigBoxSize;

namespace {

void segment(TCanvasPath &path, const TPointD &a, const TPointD &b) {
  path.moveTo(toCanvas(a)).lineTo(toCanvas(b));
}

// A line one pixel wide, not smoothed.
void line(TCanvas &canvas, const TCanvasPath &path, const TCanvasColor &color,
          unsigned short stipple = 0) {
  TCanvasPen pen;
  pen.dash = stippleToDash(stipple);
  TCanvasPaint paint(color);
  paint.antialias = false;
  canvas.strokePath(path, pen, paint);
}

// The wall is behind the scene: on the side the look comes to it.
double wallX(double phi) { return phi < 0 ? -bigBoxSize[0] : bigBoxSize[0]; }
double floorY() { return -bigBoxSize[1]; }

const TCanvasColor kPale(0.9f, 0.9f, 0.86f);

}  // namespace

//-----------------------------------------------------------------------------

TPointD Viewer3D::Look::project(const T3DPointD &p) const {
  return plane(p.z) * TPointD(p.x, p.y);
}

TAffine Viewer3D::Look::plane(double z) const {
  const double sf = std::sin(phi * M_PI_180), cf = std::cos(phi * M_PI_180);
  const double st = std::sin(theta * M_PI_180), ct = std::cos(theta * M_PI_180);
  // turned by phi about y, then by theta about x, and the depth dropped
  return TAffine(zoom * cf, 0, pan.x + zoom * z * sf,  //
                 zoom * sf * st, zoom * ct, pan.y - zoom * z * cf * st);
}

//-----------------------------------------------------------------------------

void Viewer3D::drawLayerShadow(TCanvas &canvas, const TRectD &layer,
                               double phi) {
  const double x = wallX(phi), y = floorY();
  const double xm = 0.5 * (layer.x0 + layer.x1);
  const double ym = 0.5 * (layer.y0 + layer.y1);

  TCanvasPath outline;
  outline.moveTo(toCanvas(layer.getP00()))
      .lineTo(toCanvas(layer.getP01()))
      .lineTo(toCanvas(layer.getP11()))
      .lineTo(toCanvas(layer.getP10()))
      .lineTo(toCanvas(layer.getP00()));
  line(canvas, outline, kPale);

  TCanvasPath joints;
  if (layer.y0 > y)
    segment(joints, TPointD(xm, y), TPointD(xm, layer.y0));
  else if (layer.y1 < y)
    segment(joints, TPointD(xm, y), TPointD(xm, layer.y1));
  if (layer.x0 > x)
    segment(joints, TPointD(x, ym), TPointD(layer.x0, ym));
  else if (layer.x1 < x)
    segment(joints, TPointD(x, ym), TPointD(layer.x1, ym));
  if (!joints.isEmpty()) line(canvas, joints, kPale);

  TCanvasPath shadows;
  segment(shadows, TPointD(layer.x0, y), TPointD(layer.x1, y));
  segment(shadows, TPointD(x, layer.y0), TPointD(x, layer.y1));
  line(canvas, shadows, TCanvasColor(0.f, 0.f, 0.f));
}

//-----------------------------------------------------------------------------

void Viewer3D::drawCamera(TCanvas &canvas, const Look &look,
                          const TPointD corners[4], double cameraZ,
                          std::vector<double> planes, bool reference) {
  if (planes.empty()) return;
  std::sort(planes.begin(), planes.end());

  const double x = wallX(look.phi), y = floorY();
  const TPointD centre = 0.5 * (corners[0] + corners[2]);
  // Corner j at depth z: the camera sees more of what is farther away.
  const auto corner = [&](int j, double z) {
    const double scale = (1000 + cameraZ - z) * 0.001;
    return centre + scale * (corners[j] - centre);
  };
  const auto at = [&](double px, double py, double z) {
    return look.project(T3DPointD(px, py, z));
  };

  const unsigned short stipple = reference ? 0xFFFC : 0xCCCC;
  const TCanvasColor red(1.f, 0.f, 0.f), shadow(1.f, 0.8f, 0.8f);

  for (double z : planes) {
    TCanvasPath onBox;
    segment(onBox, at(corner(0, z).x, y, z), at(corner(1, z).x, y, z));
    segment(onBox, at(x, corner(1, z).y, z), at(x, corner(2, z).y, z));
    line(canvas, onBox, shadow, stipple);

    TCanvasPath frame;
    for (int j = 0; j <= 4; ++j) {
      const TPointD c = corner(j % 4, z);
      const TCanvasPoint p = toCanvas(at(c.x, c.y, z));
      j == 0 ? frame.moveTo(p) : frame.lineTo(p);
    }
    line(canvas, frame, red, stipple);
  }
  if (planes.size() < 2) return;

  const double z0 = planes.front(), z1 = planes.back();
  TCanvasPath onBox;
  for (int j : {0, 1})
    segment(onBox, at(corner(j, z0).x, y, z0), at(corner(j, z1).x, y, z1));
  for (int j : {1, 2})
    segment(onBox, at(x, corner(j, z0).y, z0), at(x, corner(j, z1).y, z1));
  line(canvas, onBox, shadow, stipple);

  TCanvasPath edges;
  for (int j = 0; j < 4; ++j) {
    const TPointD a = corner(j, z0), b = corner(j, z1);
    segment(edges, at(a.x, a.y, z0), at(b.x, b.y, z1));
  }
  line(canvas, edges, red, stipple);
}

//-----------------------------------------------------------------------------

void Viewer3D::drawBox(TCanvas &canvas, const Look &look, double minZ) {
  const double a = bigBoxSize[0], b = bigBoxSize[1];
  const double d = wallX(look.phi), z0 = minZ, z1 = 1000;
  const auto lines = [&](std::initializer_list<T3DPointD> points,
                         const TCanvasColor &color) {
    TCanvasPath path;
    for (auto p = points.begin(); p != points.end(); p += 2)
      segment(path, look.project(p[0]), look.project(p[1]));
    line(canvas, path, color);
  };

  const auto middle = [&](const T3DPointD &p, const T3DPointD &q) {
    lines({p, q}, TCanvasColor(0.7f, 0.7f, 0.7f));
  };
  const auto floorMiddle = [&] {
    middle(T3DPointD(0, -b, z0), T3DPointD(0, -b, z1));
  };
  const auto wallMiddle = [&] {
    middle(T3DPointD(d, 0, z0), T3DPointD(d, 0, z1));
  };
  // Seen almost from its edge, the floor or the wall is a strip a few pixels
  // wide: its near border goes over its middle line.
  const double thin      = 8;
  const bool floorIsThin = std::abs(look.zoom * (z1 - z0) *
                                    std::sin(look.theta * M_PI_180)) < thin;
  const bool wallIsThin =
      std::abs(look.zoom * (z1 - z0) * std::sin(look.phi * M_PI_180)) < thin;

  if (floorIsThin) floorMiddle();
  if (wallIsThin) wallMiddle();
  lines({{-a, -b, z0}, {-a, -b, z1}, {a, -b, z0},  {a, -b, z1}, {d, b, z0},
         {d, b, z1},   {-a, -b, z0}, {a, -b, z0},  {d, -b, z0}, {d, b, z0},
         {-a, -b, z1}, {a, -b, z1},  {d, -b, z1},  {d, b, z1}},
        kPale);
  if (!floorIsThin) floorMiddle();
  if (!wallIsThin) wallMiddle();
}
