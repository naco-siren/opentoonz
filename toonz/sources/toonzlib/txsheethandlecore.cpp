// TnzLib includes
#include "toonz/textureutils.h"

#include "toonz/txsheethandlecore.h"

//=============================================================================
// TXsheetHandleCore
//-----------------------------------------------------------------------------

TXsheetHandleCore::TXsheetHandleCore() : m_xsheet(0), m_zoomFactor(100) {}

//-----------------------------------------------------------------------------

TXsheetHandleCore::~TXsheetHandleCore() {}

//-----------------------------------------------------------------------------

TXsheet *TXsheetHandleCore::getXsheet() const { return m_xsheet; }

//-----------------------------------------------------------------------------

void TXsheetHandleCore::setXsheet(TXsheet *xsheet) {
  if (m_xsheet == xsheet) return;
  m_xsheet = xsheet;
  if (m_xsheet) {
    texture_utils::invalidateTextures(m_xsheet);  // We'll be editing m_xsheet -
                                                  // which may be of a sub-xsheet
    m_listeners.notify(Event::XsheetSwitched, 0);
  }
}
