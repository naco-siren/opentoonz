// The Qt side of TFontParam (step 10g of doc/nexttoonz_core_noqt.md): the
// default font is QFont().toString(), as the default argument of its
// constructor was before. Installed when the library is loaded, so every
// program of the build with Qt gets it with nothing to call.

#include "tnotanimatableparam.h"

#include <QFont>

namespace {

std::wstring qtDefaultFont() { return QFont().toString().toStdWString(); }

struct InstallQtDefaultFont {
  InstallQtDefaultFont() { TFontParam::setDefaultFontProvider(&qtDefaultFont); }
} installQtDefaultFont;

}  // namespace
