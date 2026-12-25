#include "toonz/orientationcore.h"

#include <cassert>
#include <initializer_list>
#include <mutex>
#include <utility>

// The built-in orientations: the sizes of the default xsheet layout
// (TopToBottomOrientation and LeftToRightOrientation of toonzqt's
// orientation.cpp with the layout preference at its default).
// tests/unit/toonzlib/test_orientation_core.cpp compares them, item by item,
// with the interface's (decision Q17-E (a), step 17f).

namespace {

class BuiltInOrientation final : public OrientationCore {
public:
  BuiltInOrientation(
      std::initializer_list<std::pair<PredefinedDimension, int>> dimensions) {
    for (const auto &d : dimensions) addDimension(d.first, d.second);
  }
};

typedef PredefinedDimension D;

const BuiltInOrientation &builtInTopToBottom() {
  static const BuiltInOrientation o{{D::LAYER, 74},
                                    {D::FRAME, 20},
                                    {D::INDEX, 0},
                                    {D::SOUND_AMPLITUDE, 17},
                                    {D::FRAME_LABEL_ALIGN, 130},
                                    {D::ONION_TURN, 0},
                                    {D::QBOXLAYOUT_DIRECTION, 2},
                                    {D::CENTER_ALIGN, 4},
                                    {D::CAMERA_LAYER, 22},
                                    {D::SCALE_THRESHOLD, 57},
                                    {D::FRAME_AREA_EXPANSION, 27}};
  return o;
}

const BuiltInOrientation &builtInLeftToRight() {
  static const BuiltInOrientation o{{D::LAYER, 24},
                                    {D::FRAME, 50},
                                    {D::INDEX, 1},
                                    {D::SOUND_AMPLITUDE, 5},
                                    {D::FRAME_LABEL_ALIGN, 4164},
                                    {D::ONION_TURN, 90},
                                    {D::QBOXLAYOUT_DIRECTION, 0},
                                    {D::CENTER_ALIGN, 128},
                                    {D::CAMERA_LAYER, 24},
                                    {D::SCALE_THRESHOLD, 50},
                                    {D::FRAME_AREA_EXPANSION, 0}};
  return o;
}

OrientationsCore::Provider &provider() {
  static OrientationsCore::Provider p = nullptr;
  return p;
}

bool &asked() {
  static bool a = false;
  return a;
}

std::mutex &providerMutex() {
  static std::mutex m;
  return m;
}

}  // namespace

const std::vector<const OrientationCore *> &OrientationsCore::builtIn() {
  static const std::vector<const OrientationCore *> all = {
      &builtInTopToBottom(), &builtInLeftToRight()};
  return all;
}

void OrientationsCore::setProvider(Provider p) {
  std::lock_guard<std::mutex> lock(providerMutex());
  assert(!asked() && "OrientationsCore::setProvider() after the first use");
  provider() = p;
}

const std::vector<const OrientationCore *> &OrientationsCore::all() {
  // Asked once: the first caller makes the interface's orientations (or
  // takes the built-in ones), the others wait for it.
  static const std::vector<const OrientationCore *> all = [] {
    Provider p;
    {
      std::lock_guard<std::mutex> lock(providerMutex());
      asked() = true;
      p       = provider();
    }
    std::vector<const OrientationCore *> result = p ? p() : builtIn();
    assert(result.size() == COUNT);
    for (int i = 0; i < COUNT; ++i)
      assert(result[i]->dimension(PredefinedDimension::INDEX) == i);
    return result;
  }();
  return all;
}

const OrientationCore *OrientationsCore::topToBottom() { return all()[0]; }

const OrientationCore *OrientationsCore::leftToRight() { return all()[1]; }
