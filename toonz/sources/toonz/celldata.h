#pragma once

#ifndef CELLDATA_INCLUDED
#define CELLDATA_INCLUDED

#include "toonz/celldatacore.h"
#include "toonzqt/dvmimedata.h"

//=============================================================================
// TCellData
// The cells (toonz/celldatacore.h) as the clipboard has them.
//-----------------------------------------------------------------------------

class TCellData final : public DvMimeData, public TCellDataCore {
public:
  TCellData() {}
  TCellData(const TCellData *src) : TCellDataCore(src) {}

  TCellData *clone() const override { return new TCellData(this); }

  // data <- xsh
  void setCells(TXsheet *xsh, int r0, int c0, int r1, int c1);

  // Paste only cell numbers, in the current scene.
  bool getNumbers(TXsheet *xsh, int r0, int c0, int &r1, int &c1) const;
};

#endif
