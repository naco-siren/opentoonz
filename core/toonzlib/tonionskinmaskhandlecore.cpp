#include "toonz/tonionskinmaskhandlecore.h"

//=============================================================================
// TOnionSkinMaskHandleCore
//-----------------------------------------------------------------------------

TOnionSkinMaskHandleCore::TOnionSkinMaskHandleCore() : m_onionSkinMask() {}

//-----------------------------------------------------------------------------

TOnionSkinMaskHandleCore::~TOnionSkinMaskHandleCore() {}

//-----------------------------------------------------------------------------

const OnionSkinMask &TOnionSkinMaskHandleCore::getOnionSkinMask() const {
  return m_onionSkinMask;
}

//-----------------------------------------------------------------------------

void TOnionSkinMaskHandleCore::setOnionSkinMask(
    const OnionSkinMask &onionSkinMask) {
  m_onionSkinMask = onionSkinMask;
  m_listeners.notify(Event::OnionSkinMaskSwitched);
}

//-----------------------------------------------------------------------------

void TOnionSkinMaskHandleCore::clear() { m_onionSkinMask.clear(); }
