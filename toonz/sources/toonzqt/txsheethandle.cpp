#include "toonz/txsheethandle.h"

TXsheetHandle::TXsheetHandle() {
  addListener([this](Event event, int value) {
    switch (event) {
    case Event::XsheetSwitched:
      emit xsheetSwitched();
      break;
    case Event::XsheetChanged:
      emit xsheetChanged();
      break;
    case Event::XsheetSoundChanged:
      emit xsheetSoundChanged();
      break;
    case Event::XsheetCameraChange:
      emit xsheetCameraChange(value);
      break;
    case Event::ZoomScaleChanged:
      emit zoomScaleChanged();
      break;
    }
  });
}

TXsheetHandle::~TXsheetHandle() {}
