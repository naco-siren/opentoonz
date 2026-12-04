#pragma once

#ifndef QTHANDLE_H
#define QTHANDLE_H

// The one place the interface turns a core handle back into the Qt class
// it is (step 16d of doc/nexttoonz_core_noqt.md, decision Q16-A (b)).
//
// Every handle the program makes is a Qt class (TXsheetHandle,
// TPaletteHandle...: QObject and the core class): the application makes
// them (TApp: the nine handles and PaletteController; the panels of
// tpanels.cpp, matchline.cpp, mergecmapped.cpp their palette handles) and
// PaletteController makes its three palette handles Qt ones through the
// factory it gives its core. A core handle the interface gets back from the
// core (PaletteController's getters) is one of those; debug builds check
// it.

#include <cassert>

template <class Qt, class Core>
Qt *qtHandle(Core *core) {
  assert(!core || dynamic_cast<Qt *>(core));
  return static_cast<Qt *>(core);
}

#endif
