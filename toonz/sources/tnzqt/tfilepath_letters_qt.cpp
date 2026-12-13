// The order of frame letters off Apple, in the build with Qt: Qt's (ICU or
// the C library). On Apple tfilepath.cpp asks CoreFoundation, which is what
// Qt does there. In tnzcore until step 20e of doc/nexttoonz_core_noqt.md
// makes it a service.

#include "tfilepath.h"

#include <QString>

#ifndef __APPLE__
int TFrameId::compareLetters(const std::wstring &a, const std::wstring &b) {
  return QString::localeAwareCompare(QString::fromStdWString(a),
                                     QString::fromStdWString(b));
}
#endif
