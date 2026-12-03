#pragma once

#ifndef TIIO_PNG_INCLUDED
#define TIIO_PNG_INCLUDED

#include "tiio.h"
// #include "timage_io.h"
#include "tproperty.h"

//===========================================================================

namespace Tiio {

//===========================================================================

class PngWriterProperties final : public TPropertyGroup {
public:
  // TEnumProperty m_pixelSize;
  TBoolProperty m_matte;

  PngWriterProperties();
  void updateTranslation() override;
};

//===========================================================================

Tiio::Reader *makePngReader();
Tiio::Writer *makePngWriter();

}  // namespace Tiio

#endif  // TIIO_PNG_INCLUDED