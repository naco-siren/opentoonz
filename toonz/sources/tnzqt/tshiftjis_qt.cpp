// The psd layer names' Shift-JIS in the build with Qt (fromShiftJis,
// tconvert.h): QTextCodec's "SJIS", as toonzlib decoded them before step
// 17e. On Linux, where Qt is built with ICU, that is ICU's converter, not
// the table fromShiftJisAsQString reproduces (known issue 85); keeping
// QTextCodec here keeps the build with Qt as it was there too.

#include "tconvert.h"

#include <QByteArray>
#include <QString>
#include <QTextCodec>

std::wstring fromShiftJisWithQt(const std::string &bytes) {
  QTextCodec *codec = QTextCodec::codecForName("SJIS");
  return codec->toUnicode(bytes.c_str()).toStdWString();
}
