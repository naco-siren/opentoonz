// The default history text of an undo, translated as before step 16 of
// doc/nexttoonz_core_noqt.md (QObject::tr, the "QObject" context of the
// translations). Only the build with Qt compiles this file.

#include <QObject>
#include <QString>

#include <string>

std::wstring undoDefaultHistoryString() {
  return QObject::tr("Unidentified Action").toStdWString();
}
