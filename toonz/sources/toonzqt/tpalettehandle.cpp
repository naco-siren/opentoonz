#include "toonz/tpalettehandle.h"

TPaletteHandle::TPaletteHandle() {
  addListener([this](Event event, bool value) {
    switch (event) {
    case Event::PaletteSwitched:
      emit paletteSwitched();
      break;
    case Event::PaletteChanged:
      emit paletteChanged();
      break;
    case Event::PaletteTitleChanged:
      emit paletteTitleChanged();
      break;
    case Event::ColorStyleSwitched:
      emit colorStyleSwitched();
      break;
    case Event::ColorStyleChanged:
      emit colorStyleChanged(value);
      break;
    case Event::ColorStyleChangedOnMouseRelease:
      emit colorStyleChangedOnMouseRelease();
      break;
    case Event::PaletteDirtyFlagChanged:
      emit paletteDirtyFlagChanged();
      break;
    case Event::PaletteLockChanged:
      emit paletteLockChanged();
      break;
    case Event::BroadcastPaletteChanged:
      emit broadcastPaletteChanged();
      break;
    case Event::BroadcastPaletteTitleChanged:
      emit broadcastPaletteTitleChanged();
      break;
    case Event::BroadcastColorStyleSwitched:
      emit broadcastColorStyleSwitched();
      break;
    case Event::BroadcastColorStyleChanged:
      emit broadcastColorStyleChanged(value);
      break;
    case Event::BroadcastColorStyleChangedOnMouseRelease:
      emit broadcastColorStyleChangedOnMouseRelease();
      break;
    }
  });
}

TPaletteHandle::~TPaletteHandle() {}
