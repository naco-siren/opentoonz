#pragma once

#ifndef TTIO_EXR_INCLUDED
#define TTIO_EXR_INCLUDED

#include "tiio.h"
#include "tproperty.h"

namespace Tiio {

//===========================================================================

class ExrWriterProperties final : public TPropertyGroup {
public:
  TEnumProperty m_compressionType;
  TEnumProperty m_storageType;
  TEnumProperty m_bitsPerPixel;
  TDoubleProperty m_colorSpaceGamma;

  ExrWriterProperties();

  void updateTranslation() override;
};

//===========================================================================

Tiio::Reader* makeExrReader();
Tiio::Writer* makeExrWriter();
}  // namespace Tiio

#endif