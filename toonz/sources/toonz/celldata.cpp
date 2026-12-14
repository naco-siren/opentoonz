#include "celldata.h"

#include "tapp.h"
#include "toonz/tscenehandle.h"

//-----------------------------------------------------------------------------

void TCellData::setCells(TXsheet *xsh, int r0, int c0, int r1, int c1) {
  TCellDataCore::setCells(xsh, r0, c0, r1, c1);
  setText("TCellData");
}

//-----------------------------------------------------------------------------

bool TCellData::getNumbers(TXsheet *xsh, int r0, int c0, int &r1,
                           int &c1) const {
  return TCellDataCore::getNumbers(
      xsh, TApp::instance()->getCurrentScene()->getScene(), r0, c0, r1, c1);
}
