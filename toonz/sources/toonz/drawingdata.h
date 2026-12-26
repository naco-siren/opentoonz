#pragma once

#ifndef DRAWINGDATA_INCLUDED
#define DRAWINGDATA_INCLUDED

#include "toonz/drawingdatacore.h"
#include "toonzqt/dvmimedata.h"

//=============================================================================
// DrawingData
// Sono i fotogrammi della filmstrip
// (toonz/drawingdatacore.h), as the clipboard has them
//-----------------------------------------------------------------------------

class DrawingData final : public DvMimeData, public DrawingDataCore {
public:
  DrawingData() {}
  DrawingData(const DrawingDataCore *src) : DrawingDataCore(src) {}

  DrawingData *clone() const override;

  // Before the frames go in the level: asks which palette to keep when they
  // are of another level. False: the user does not want them there.
  bool askWhichPalette(TXshSimpleLevel *sl, bool &keepOriginalPalette) const;

  // data -> filmstrip
  // Asks which palette to keep when the frames are of another level, and says
  // when styles were added.
  bool getLevelFrames(TXshSimpleLevel *sl, std::set<TFrameId> &frames,
                      ImageSetType setType, bool cloneImages,
                      bool &keepOriginalPalette, bool isRedo = false) const;
};

#endif  // DRAWINGDATA_INCLUDED
