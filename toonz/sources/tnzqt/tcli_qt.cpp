// The arguments of the command line in the local 8-bit encoding (step 10g of
// doc/nexttoonz_core_noqt.md): converted with Qt, as tcli.h did inline.
// Built with Qt only.

#include "tcli.h"

#include <QString>

namespace TCli {

bool fromStr(std::string &value, std::string s) {
  value = QString::fromLocal8Bit(s.c_str()).toStdString();
  return true;
}

bool fromStr(TFilePath &value, std::string s) {
  value = TFilePath(QString::fromLocal8Bit(s.c_str()).toStdWString());
  return true;
}

}  // namespace TCli
