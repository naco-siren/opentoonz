#include "toonz/tobjecthandle.h"

TObjectHandle::TObjectHandle() {
  addListener([this](Event event, bool value) {
    switch (event) {
    case Event::ObjectSwitched:
      emit objectSwitched();
      break;
    case Event::ObjectChanged:
      emit objectChanged(value);
      break;
    case Event::SplineChanged:
      emit splineChanged();
      break;
    }
  });
}

TObjectHandle::~TObjectHandle() {}
