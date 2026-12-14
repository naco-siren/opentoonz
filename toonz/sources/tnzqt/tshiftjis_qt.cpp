// The psd layer names' Shift-JIS on the desktop (tconvert.h): QTextCodec's
// "SJIS", as toonzlib decoded them before step 17e of
// doc/nexttoonz_core_noqt.md and TLevelReaderPsd encoded them before step
// 14c. On Linux, where Qt is built with ICU, that is ICU's converter, not
// the table fromShiftJisAsQString reproduces (known issue 85).

#include "qtservices.h"

#include <QByteArray>
#include <QString>
#include <QTextCodec>

std::wstring fromShiftJisWithQt(const std::string &bytes) {
  QTextCodec *codec = QTextCodec::codecForName("SJIS");
  return codec->toUnicode(bytes.c_str()).toStdWString();
}

std::string toShiftJisWithQt(const std::string &utf8) {
  QTextCodec *codec = QTextCodec::codecForName("SJIS");
  return codec->fromUnicode(QString::fromStdString(utf8)).toStdString();
}
