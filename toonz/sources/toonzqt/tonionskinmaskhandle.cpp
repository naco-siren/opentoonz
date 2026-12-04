#include "toonz/tonionskinmaskhandle.h"

TOnionSkinMaskHandle::TOnionSkinMaskHandle() {
  addListener([this](Event event) {
    switch (event) {
    case Event::OnionSkinMaskChanged:
      emit onionSkinMaskChanged();
      break;
    case Event::OnionSkinMaskSwitched:
      emit onionSkinMaskSwitched();
      break;
    }
  });
}

TOnionSkinMaskHandle::~TOnionSkinMaskHandle() {}
