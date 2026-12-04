#include "toonz/tcolumnhandle.h"

TColumnHandle::TColumnHandle() {
  addListener([this](Event event) {
    switch (event) {
    case Event::ColumnIndexSwitched:
      emit columnIndexSwitched();
      break;
    }
  });
}

TColumnHandle::~TColumnHandle() {}
