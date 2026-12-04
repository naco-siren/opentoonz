#include "toonz/tfxhandle.h"

TFxHandle::TFxHandle() : m_previousActionString() {
  addListener([this](Event event) {
    switch (event) {
    case Event::FxSwitched:
      emit fxSwitched();
      break;
    case Event::FxChanged:
      emit fxChanged();
      break;
    case Event::FxPresetSaved:
      emit fxPresetSaved();
      break;
    case Event::FxPresetRemoved:
      emit fxPresetRemoved();
      break;
    case Event::FxSettingsShouldBeSwitched:
      emit fxSettingsShouldBeSwitched();
      break;
    }
  });
}

TFxHandle::~TFxHandle() {}

void TFxHandle::onColumnChanged() {}
