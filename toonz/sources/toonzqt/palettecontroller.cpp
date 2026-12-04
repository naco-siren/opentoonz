// The style editor's palettes for the interface (palettecontroller.h, step
// 16d of doc/nexttoonz_core_noqt.md).

#include "toonz/palettecontroller.h"

PaletteController::PaletteController()
    : PaletteControllerCore([]() { return new TPaletteHandle; }) {
  addListener([this](const Notification &n) {
    switch (n.event) {
    case Event::ColorAutoApplyEnabled:
      emit colorAutoApplyEnabled(n.on);
      break;
    case Event::ColorSampleChanged:
      emit colorSampleChanged(n.color);
      break;
    case Event::CheckPaletteLock:
      emit checkPaletteLock();
      break;
    case Event::ColorPassivePicked:
      emit colorPassivePicked(
          QColor(n.color.r, n.color.g, n.color.b, n.color.m));
      break;
    case Event::StylePassivePicked:
      emit stylePassivePicked(n.ink, n.paint, n.tone);
      break;
    }
  });
}

PaletteController::~PaletteController() {}
