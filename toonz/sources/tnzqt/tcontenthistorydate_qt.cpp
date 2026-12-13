// The date TContentHistory writes on the desktop: with the system locale's
// month names (doc/nexttoonz_core_noqt.md, 8d-0).

#include "qtservices.h"

#include <QDateTime>
#include <QString>

#include <string>

std::wstring formatHistoryDateWithQt(long long msecs) {
  return QDateTime::fromMSecsSinceEpoch(msecs)
      .toString("dd MMM yy   hh:mm")
      .toStdWString();
}
