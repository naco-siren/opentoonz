// The date TContentHistory writes, in the build with Qt: with the system
// locale's month names (doc/nexttoonz_core_noqt.md, 8d-0).

#include <QDateTime>
#include <QString>

#include <string>

std::wstring formatHistoryDateWithQt(long long msecs) {
  return QDateTime::fromMSecsSinceEpoch(msecs)
      .toString("dd MMM yy   hh:mm")
      .toStdWString();
}
