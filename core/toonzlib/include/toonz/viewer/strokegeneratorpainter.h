#pragma once

#ifndef STROKEGENERATORPAINTER_H
#define STROKEGENERATORPAINTER_H

// The tools' preview of the stroke being drawn.

#include "tcommon.h"

class StrokeGenerator;
class TToolPainter;

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//! The track with its thickness, and a disk at both ends, in the painter's
//! colour.
DVAPI void drawAllFragments(TToolPainter &painter,
                            const StrokeGenerator &generator);

//! What the track goes around, its thickness ignored (where the track crosses
//! itself, by the even-odd rule). Nothing with fewer than three points.
DVAPI void fillInside(TToolPainter &painter, const StrokeGenerator &generator);

#endif
