#include "toonz/txshlevelhandlecore.h"

#include "toonz/txshlevel.h"
#include "toonz/txshsimplelevel.h"

//=============================================================================
// TXshLevelHandleCore
//-----------------------------------------------------------------------------

TXshLevelHandleCore::TXshLevelHandleCore() : m_level(0) {}

//-----------------------------------------------------------------------------

TXshLevelHandleCore::~TXshLevelHandleCore() {
  if (m_level) m_level->release();
}

//-----------------------------------------------------------------------------

TXshLevel *TXshLevelHandleCore::getLevel() const { return m_level; }

//-----------------------------------------------------------------------------

TXshSimpleLevel *TXshLevelHandleCore::getSimpleLevel() const {
  if (!m_level)
    return 0;
  else
    return m_level->getSimpleLevel();
}

//-----------------------------------------------------------------------------

void TXshLevelHandleCore::setLevel(TXshLevel *level) {
  if (m_level == level) return;
  TXshLevel *oldLevel = m_level;
  m_level             = level;
  if (level) level->addRef();
  // the old level is passed only when it still exists
  bool levelExists = oldLevel ? oldLevel->getRefCount() > 1 : false;
  if (oldLevel) oldLevel->release();
  m_listeners.notify(Event::XshLevelSwitched, levelExists ? oldLevel : 0);
}
