// The QString member of TContentHistory (tcontenthistory.h), in the build
// with Qt (doc/nexttoonz_core_noqt.md, Q2 and 8d-0).

#include "tcontenthistory.h"

#include <QString>

const QString TContentHistory::serialize() const {
  return QString::fromStdWString(serializeW());
}
