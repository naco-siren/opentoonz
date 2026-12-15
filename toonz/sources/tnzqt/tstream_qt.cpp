// The QString operators of TOStream and TIStream (tstream.h), for the code
// on the Qt side; built with Qt only (doc/nexttoonz_core_noqt.md, step 5).

#include "tstream.h"

#include <QString>

TOStream &TOStream::operator<<(QString v) {
  // It wrote what operator<<(std::string) writes, line for line.
  return operator<<(v.toStdString());
}

TIStream &TIStream::operator>>(QString &v) {
  // What operator>>(std::string &) reads, as UTF-8, the way it is written
  // (known issue 28: each byte was appended through QChar's integer
  // constructor, so a byte from 0x80 up became 0xFF00 plus the byte: 0xC3
  // came back as U+FFC3, and a name grew each time it was read and saved).
  // A file saved after such a read keeps those characters, which now read
  // back as they were saved.
  std::string s;
  operator>>(s);
  v = QString::fromStdString(s);
  return *this;
}
