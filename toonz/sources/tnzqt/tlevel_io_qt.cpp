// The QStringList members of TLevelReader and TLevelWriter (tlevel_io.h);
// built with Qt only (doc/nexttoonz_core_noqt.md, 8d-0).

#include "tlevel_io.h"

#include <QString>
#include <QStringList>

namespace {
void append(QStringList &out, const std::vector<std::string> &names) {
  for (const std::string &n : names) out.push_back(QString::fromStdString(n));
}
}  // namespace

void TLevelReader::getSupportedFormats(QStringList &names) {
  std::vector<std::string> v;
  getSupportedFormats(v);
  append(names, v);
}

//-----------------------------------------------------------

void TLevelWriter::getSupportedFormats(QStringList &names,
                                       bool onlyRenderFormats) {
  std::vector<std::string> v;
  getSupportedFormats(v, onlyRenderFormats);
  append(names, v);
}
