// The default font of TFontParam on the desktop (step 10g of
// doc/nexttoonz_core_noqt.md): QFont().toString(), as the default argument
// of its constructor was before.

#include "qtservices.h"

#include <QFont>
#include <QString>

std::wstring defaultFontWithQt() { return QFont().toString().toStdWString(); }
