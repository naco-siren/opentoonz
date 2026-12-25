// The core's half of TOffscreenSurface (step 10c of
// doc/nexttoonz_core_noqt.md): the factory a program installs. No Qt.

#include "toffscreensurface.h"

#include <atomic>

namespace {
std::atomic<TOffscreenSurface::Factory> installedFactory(nullptr);
}

TOffscreenSurface::~TOffscreenSurface() {}

std::shared_ptr<TOffscreenSurface> TOffscreenSurface::create() {
  Factory factory = installedFactory.load();
  return factory ? factory() : std::shared_ptr<TOffscreenSurface>();
}

void TOffscreenSurface::setFactory(Factory factory) {
  installedFactory.store(factory);
}
