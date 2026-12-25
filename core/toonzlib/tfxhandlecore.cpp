#include "toonz/tfxhandlecore.h"

#include "tfx.h"

//=============================================================================
// TFxHandleCore
//-----------------------------------------------------------------------------

TFxHandleCore::TFxHandleCore() : m_fx(0) {}

//-----------------------------------------------------------------------------

TFxHandleCore::~TFxHandleCore() {
  if (m_fx) m_fx->release();
  m_fx = 0;
}

//-----------------------------------------------------------------------------

void TFxHandleCore::setFx(TFx *fx, bool doSwitchFxSettings) {
  if (m_fx == fx) return;
  if (fx) fx->addRef();
  if (m_fx) m_fx->release();
  m_fx = fx;
  if (!m_listeners.notify(Event::FxSwitched)) return;
  // Prevent signaling fxSettingsShouldBeSwitched when "Insert Fx" or
  // "Replace Fx" commands are executed
  if (doSwitchFxSettings)
    m_listeners.notify(Event::FxSettingsShouldBeSwitched);
}
