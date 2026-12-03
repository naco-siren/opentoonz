#pragma once

#ifndef OVERALLDESIGNER_H
#define OVERALLDESIGNER_H

/**
 * @author  Fabrizio Morciano <fabrizio.morciano@gmail.com>
 */

#include "tcommon.h"
//#include "tgeometry.h"

#include "ext/Designer.h"

// Defined in tnzglview since step 12c of doc/nexttoonz_core_noqt.md (the
// desktop OpenGL out of tnzext); the header stays in include/ext/.
#undef DVAPI
#undef DVVAR
#ifdef TNZGLVIEW_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

namespace ToonzExt {
class DVAPI OverallDesigner final : public Designer {
  int x_, y_;
  double scale_, pixelSize_;

  void setPosition();

public:
  OverallDesigner(int x, int y);
  virtual ~OverallDesigner();
  void draw(SmoothDeformation *) override;
  void draw(CornerDeformation *) override;
  void draw(StraightCornerDeformation *) override;
  void draw(StrokeDeformation *) override;
  void draw(Selector *) override;
  double getPixelSize2() const override;  // from the OpenGL matrix
};
}
#endif /* OVERALLDESIGNER_H */
//-----------------------------------------------------------------------------
//  End Of File
//-----------------------------------------------------------------------------
