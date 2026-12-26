#pragma once

#ifndef TOOLRASTER_H
#define TOOLRASTER_H

// What the tools put into a drawing pixel by pixel, not on the viewer: the
// soft tip of the brushes, the inside of a shape drawn by hand.

#include "traster.h"
#include "tgeometry.h"
#include "tcommon.h"

#include <utility>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TNZTOOLS_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class TStroke;

//! The soft tip of a brush: how opaque it is from its center to its edge.
struct BrushPad {
  int m_size = 0;  //!< the diameter the stops were made for
  //! the distance from the center (0 to 1) and the opacity (0 to 255) there
  std::vector<std::pair<double, int>> m_stops;
};

//-----------------------------------------------------------------------------

//! This one uses no library. The Qt program still installs the one that draws
//! with QPainter, as it always has: the two differ by a few 255ths at the edge
//! (tests/unit/tnztools_qt measures it).
class DVAPI TToolRaster {
public:
  virtual ~TToolRaster() {}

  //! A stroke's tips are gathered in a raster of their own, \p tips: black,
  //! the matte is their opacity. \p p.thick is the tip's diameter.
  virtual void addTip(const TRaster32P &tips, const BrushPad &pad,
                      const TThickPoint &p, double opacity) const;
  //! A disk whose opacity takes the place of the one there.
  virtual void stampDisk(const TRaster32P &tips, const TThickPoint &p,
                         double opacity) const;

  //! \p ras in \p rect is \p backup (of the same type, 32 bit or gray) with
  //! the tips painted over it in \p color, or erased from it.
  virtual void paint(const TRasterP &ras, const TRasterP &backup,
                     const TRaster32P &tips, const TPixel32 &color,
                     const TRect &rect, double opacity) const;
  virtual void erase(const TRasterP &ras, const TRasterP &backup,
                     const TRaster32P &tips, const TRect &rect,
                     double opacity) const;

  //! The inside of \p outline and a line one pixel wide along it, in black,
  //! premultiplied; \p origin is the point at the corner of the raster.
  virtual TRaster32P fillShape(const TStroke &outline, const TDimension &size,
                               const TPoint &origin, bool antialias) const;

  static const TToolRaster *instance();
  //! \p raster must live as long as the program; nullptr: the default.
  static void install(const TToolRaster *raster);
};

#endif
