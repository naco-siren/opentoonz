#pragma once

#ifndef TRECTUNION_H
#define TRECTUNION_H

#include "tgeometry.h"

#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TNZCORE_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//! A set of integer points made of rectangles: what QRegion was for the fx
//! cache (TCacheResource) until step 10f of doc/nexttoonz_core_noqt.md, with
//! only the operations the cache uses. It is kept as rectangles that do not
//! overlap; TRect corners are inclusive, as everywhere in the core. Two
//! unions with the same points may hold different rectangles: compare them
//! with contains(), never by their rectangles.
class DVAPI TRectUnion {
  std::vector<TRect> m_rects;  // pairwise disjoint, none empty

public:
  TRectUnion() {}
  explicit TRectUnion(const TRect &rect);

  bool isEmpty() const { return m_rects.empty(); }
  //! The rectangles, disjoint, in no particular order.
  const std::vector<TRect> &rects() const { return m_rects; }
  //! The smallest rectangle holding every point; TRect() when empty.
  TRect boundingRect() const;
  //! The number of points.
  long long area() const;

  bool contains(const TPoint &p) const;
  //! Whether every point of \p rect is in the union (true for an empty
  //! rect).
  bool contains(const TRect &rect) const;
  bool intersects(const TRect &rect) const;
  bool intersects(const TRectUnion &other) const;
  TRectUnion intersected(const TRect &rect) const;

  //! Adds the points of \p rect.
  TRectUnion &operator+=(const TRect &rect);
  //! Removes the points of \p rect.
  TRectUnion &operator-=(const TRect &rect);
};

#endif
