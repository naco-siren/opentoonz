#include "toonz/tcolumnhandlecore.h"

//=============================================================================
// TColumnHandleCore
//-----------------------------------------------------------------------------

TColumnHandleCore::TColumnHandleCore() : m_column(0), m_columnIndex(-1) {}

//-----------------------------------------------------------------------------

TColumnHandleCore::~TColumnHandleCore() {}

//-----------------------------------------------------------------------------

TXshColumn *TColumnHandleCore::getColumn() const { return m_column; }

//-----------------------------------------------------------------------------

void TColumnHandleCore::setColumn(TXshColumn *column) {
  if (m_column == column) return;
  m_column = column;
}

//-----------------------------------------------------------------------------

void TColumnHandleCore::setColumnIndex(int index) {
  if (m_columnIndex == index) return;
  m_columnIndex = index;
  m_listeners.notify(Event::ColumnIndexSwitched);
}
