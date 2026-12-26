#include "toonz/viewer/strokegeneratorpainter.h"

#include "toonz/preferences.h"
#include "toonz/strokegenerator.h"
#include "toonz/viewer/toolpainter.h"

#include <algorithm>
#include <vector>

namespace {

// The band the track fills between two of its points.
void fillBand(TToolPainter &painter, const TPointD &a0, const TPointD &a1,
              const TPointD &b0, const TPointD &b1) {
  if (a0 == a1 && b0 == b1) return;
  painter.begin(TToolPainter::Polygon);
  painter.vertex(a0);
  painter.vertex(a1);
  painter.vertex(b1);
  painter.vertex(b0);
  painter.end();
}

}  // namespace

//-----------------------------------------------------------------------------

void drawAllFragments(TToolPainter &painter, const StrokeGenerator &generator) {
  const std::vector<TThickPoint> &points = generator.getPoints();
  if (points.empty()) return;
  const int count = (int)points.size();

  const double least = 0.01;
  if (points[0].thick >= least) painter.drawDisk(points[0], points[0].thick);

  // From half the thickness to one side of each point to half to the other,
  // square to the way from the point before to the point after.
  const bool showThinLines = Preferences::instance()->getShow0ThickLines();
  TPointD before0, before1;
  for (int i = 0; count > 1 && i < count; ++i) {
    const TThickPoint &p = points[i];
    const TPointD along =
        points[std::min(i + 1, count - 1)] - points[std::max(i - 1, 0)];
    const double thick = p.thick == 0 && showThinLines ? 0.1 : p.thick;
    const TPointD side = thick * normalizeOrZero(rotate90(along));
    const TPointD p0 = p + side, p1 = p - side;
    if (i > 0) {
      fillBand(painter, before0, before1, p0, p1);
      painter.drawSegment(points[i - 1], p);
    }
    before0 = p0;
    before1 = p1;
  }

  if (points.back().thick >= least)
    painter.drawDisk(points.back(), points.back().thick);
}

//-----------------------------------------------------------------------------

void fillInside(TToolPainter &painter, const StrokeGenerator &generator) {
  const std::vector<TThickPoint> &points = generator.getPoints();
  if (points.size() < 3) return;

  TCanvasPath path;
  path.moveTo({points[0].x, points[0].y});
  for (std::size_t i = 1; i < points.size(); ++i)
    path.lineTo({points[i].x, points[i].y});
  path.close();

  TCanvasPaint paint(painter.color());
  paint.antialias = false;
  painter.canvas().fillPath(path, TCanvasFillRule::EvenOdd, paint);
}
