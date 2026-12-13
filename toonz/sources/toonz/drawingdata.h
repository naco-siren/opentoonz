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
  DrawingData(const DrawingData *src) : DrawingDataCore(src) {}

  void releaseData() override;
  ~DrawingData();

  DrawingData *clone() const override;

  // data -> filmstrip
  // Asks which palette to keep when the frames are of another level, and says
  // when styles were added.
  bool getLevelFrames(TXshSimpleLevel *sl, std::set<TFrameId> &frames,
                      ImageSetType setType, bool cloneImages,
                      bool &keepOriginalPalette, bool isRedo = false) const;
};

#endif  // DRAWINGDATA_INCLUDED
