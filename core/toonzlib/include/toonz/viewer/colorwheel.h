#pragma once

#ifndef COLORWHEEL_H
#define COLORWHEEL_H

// The colour wheel of the style editor: a hexagon of hues and saturations,
// and next to it a triangle of saturations and values (step 8 of
// doc/nexttoonz_phase3_canvas.md). Where things are, what is under the
// pointer, and the picture; the window and its events are the shell's.
//
// Positions are in pixels from the window's top left corner, down, as a
// shell's events have them.

#include "tgeometry.h"
#include "tpixel.h"

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class TCanvas;

namespace ColorWheel {

//! As the style editor counts: 0 to 359, 0 to 100, 0 to 100.
struct Color {
  int hue = 0, saturation = 0, value = 0;
};

//! The style editor's (ColorModel, whose QColor these are the arithmetic of).
//! A grey has the hue 0.
DVAPI TPixel32 toPixel(const Color &color, int matte = 255);
DVAPI Color fromPixel(const TPixel32 &pixel);

enum class Part { None, Wheel, Triangle };

class DVAPI Layout {
  TDimension m_size;
  TPointD m_origin;
  float m_edge = 0, m_height = 0;  // of one of the hexagon's six triangles
  TPointD m_wheel[7];              // the centre first; from m_origin
  TPointD m_triangle[3];           // the full colour, black, white

public:
  //! As large as fits in a window of \p size.
  explicit Layout(const TDimension &size);

  Part partAt(const TPoint &pos) const;

  //! \p color with what is picked at \p pos in \p part: hue and saturation
  //! from the wheel, saturation and value from the triangle. Outside of the
  //! part, where a drag may lead, the nearest there is.
  Color pick(Part part, const TPoint &pos, Color color) const;

  //! Both parts, with a square at \p color, on a canvas as large as the
  //! window, whose y goes up. The background is the caller's.
  void draw(TCanvas &canvas, const Color &color) const;
};

}  // namespace ColorWheel

#endif  // COLORWHEEL_H
