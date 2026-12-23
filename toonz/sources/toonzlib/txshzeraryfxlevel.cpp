

#include "toonz/txshzeraryfxlevel.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshzeraryfxcolumn.h"

//-----------------------------------------------------------------------------

DEFINE_CLASS_CODE(TXshZeraryFxLevel, 51)

PERSIST_IDENTIFIER(TXshZeraryFxLevel, "zeraryFxLevel")

//-----------------------------------------------------------------------------

TXshZeraryFxLevel::TXshZeraryFxLevel()
    : TXshLevel(m_classCode, L""), m_zeraryFxColumn(0), m_ownsColumn(false) {
  m_type = ZERARYFX_XSHLEVEL;
}

//-----------------------------------------------------------------------------

TXshZeraryFxLevel::~TXshZeraryFxLevel() {
  if (m_zeraryFxColumn && m_ownsColumn) m_zeraryFxColumn->release();
}

//-------------------------------------------------------------------

void TXshZeraryFxLevel::setOwnColumn(TXshZeraryFxColumn *column) {
  if (m_zeraryFxColumn && m_ownsColumn) m_zeraryFxColumn->release();
  m_zeraryFxColumn = column;
  m_ownsColumn     = false;
}

//-------------------------------------------------------------------

void TXshZeraryFxLevel::setColumn(TXshZeraryFxColumn *column) {
  if (column) column->addRef();
  if (m_zeraryFxColumn && m_ownsColumn) m_zeraryFxColumn->release();
  m_zeraryFxColumn = column;
  m_ownsColumn     = true;
}

//-----------------------------------------------------------------------------

void TXshZeraryFxLevel::loadData(TIStream &is) {}

//-----------------------------------------------------------------------------

void TXshZeraryFxLevel::saveData(TOStream &os) {}

//-----------------------------------------------------------------------------

void TXshZeraryFxLevel::load() {}

//-----------------------------------------------------------------------------

void TXshZeraryFxLevel::save() {}
