#pragma once

#ifndef KEYFRAMEDATA_INCLUDED
#define KEYFRAMEDATA_INCLUDED

#include "toonz/keyframedatacore.h"
#include "toonzqt/dvmimedata.h"

//=============================================================================
// TKeyframeData
// Keyframes on the clipboard.
//-----------------------------------------------------------------------------

class TKeyframeData final : public DvMimeData, public TKeyframeDataCore {
public:
  TKeyframeData() {}
  TKeyframeData(const TKeyframeData *src) : TKeyframeDataCore(*src) {}

  TKeyframeData *clone() const override { return new TKeyframeData(this); }
};

#endif  // KEYFRAMEDATA_INCLUDED
