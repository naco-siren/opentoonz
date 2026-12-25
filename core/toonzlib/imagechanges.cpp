// The image change notifications (toonz/imagechanges.h, step 17.1d of
// doc/nexttoonz_core_noqt.md).

#include "toonz/imagechanges.h"

#include <algorithm>
#include <mutex>
#include <vector>

namespace {

std::mutex &listenersMutex() {
  static std::mutex m;
  return m;
}

std::vector<ImageChanges::Listener *> &listeners() {
  static std::vector<ImageChanges::Listener *> l;
  return l;
}

// The listeners now (they are added at start-up; a copy, so that none is
// called with the lock held).
std::vector<ImageChanges::Listener *> currentListeners() {
  std::lock_guard<std::mutex> lock(listenersMutex());
  return listeners();
}

}  // namespace

void ImageChanges::addListener(Listener *listener) {
  std::lock_guard<std::mutex> lock(listenersMutex());
  listeners().push_back(listener);
}

void ImageChanges::removeListener(Listener *listener) {
  std::lock_guard<std::mutex> lock(listenersMutex());
  auto &l = listeners();
  l.erase(std::remove(l.begin(), l.end(), listener), l.end());
}

void ImageChanges::levelFrameChanged(const TXshSimpleLevel *level,
                                     const TFrameId &fid) {
  for (Listener *l : currentListeners()) l->onLevelFrameChanged(level, fid);
}

void ImageChanges::xsheetChanged(const TXsheet *xsheet) {
  for (Listener *l : currentListeners()) l->onXsheetChanged(xsheet);
}
