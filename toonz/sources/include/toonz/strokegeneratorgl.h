#pragma once

#ifndef STROKEGENERATORGL_H
#define STROKEGENERATORGL_H

// The tools' preview of the stroke being drawn, with OpenGL: what were
// StrokeGenerator's draw methods until step 17.1c of
// doc/nexttoonz_core_noqt.md (toonzglview, toonzlib keeping the geometry).

#include "tcommon.h"

class StrokeGenerator;

#undef DVAPI
#undef DVVAR
#ifdef TOONZGLVIEW_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//! The fragments added since the last call.
DVAPI void drawLastFragments(StrokeGenerator &generator);

//! All the fragments, with a disk at both ends.
DVAPI void drawAllFragments(StrokeGenerator &generator);

//! The points as a filled polygon (with a stencil for its overlaps), with a
//! disk at both ends; fewer than three points: drawAllFragments().
DVAPI void drawFilledStroke(StrokeGenerator &generator);

#endif
