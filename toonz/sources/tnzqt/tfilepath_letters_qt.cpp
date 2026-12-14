// The order of frame letters off Apple (TFrameId::setLetterOrder): Qt's,
// ICU's or the C library's. On Apple tfilepath.cpp asks CoreFoundation, which
// is what Qt does there.

#include "qtservices.h"

#include <QString>

int compareLettersWithQt(const std::wstring &a, const std::wstring &b) {
  return QString::localeAwareCompare(QString::fromStdWString(a),
                                     QString::fromStdWString(b));
}
