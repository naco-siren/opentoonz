// The core tests have gtest's main(): with Qt, an object of the test program
// installs Qt behind the core's services before it, as the desktop's
// programs do first in theirs (TnzQt::installServices(), step 20e of
// doc/nexttoonz_core_noqt.md).

#include "tnzqt.h"

namespace {
struct InstallQtServices {
  InstallQtServices() { TnzQt::installServices(); }
} installQtServices;
}  // namespace
