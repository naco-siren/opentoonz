// The desktop's translator of the core's text, stored in data or shown
// (ttranslatabletext.h, doc/nexttoonz_core_noqt.md step 7).

#include "qtservices.h"

#include "ttranslatabletext.h"

#include <QCoreApplication>
#include <QString>

std::wstring translateWithQt(const TTranslatableText& text) {
  return QCoreApplication::translate(
             text.context.c_str(), text.source.c_str(),
             text.comment.empty() ? nullptr : text.comment.c_str())
      .toStdWString();
}
