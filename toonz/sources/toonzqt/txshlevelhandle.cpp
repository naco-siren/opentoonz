#include "toonz/txshlevelhandle.h"

TXshLevelHandle::TXshLevelHandle() {
  addListener([this](Event event, TXshLevel *level) {
    switch (event) {
    case Event::XshLevelSwitched:
      emit xshLevelSwitched(level);
      break;
    case Event::XshLevelChanged:
      emit xshLevelChanged();
      break;
    case Event::XshLevelViewChanged:
      emit xshLevelViewChanged();
      break;
    case Event::XshLevelTitleChanged:
      emit xshLevelTitleChanged();
      break;
    case Event::XshCanvasSizeChanged:
      emit xshCanvasSizeChanged();
      break;
    }
  });
}

TXshLevelHandle::~TXshLevelHandle() {}
