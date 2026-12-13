// The level formats' matching with QRegularExpression, as before step 15c of
// doc/nexttoonz_core_noqt.md (Preferences::LevelFormat::matches). Only the
// build with Qt compiles this file.

#include <QRegularExpression>
#include <QString>

#include <string>

bool levelFormatMatchesWithQt(const std::wstring &pattern,
                              const std::wstring &path) {
  const QRegularExpression re(QString::fromStdWString(pattern),
                              QRegularExpression::CaseInsensitiveOption);
  const QString subject           = QString::fromStdWString(path);
  const QRegularExpressionMatch m = re.match(subject);
  return m.hasMatch() && m.capturedLength(0) == subject.length();
}
