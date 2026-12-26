#pragma once

#ifndef TTRANSLATABLETEXT_INCLUDED
#define TTRANSLATABLETEXT_INCLUDED

#include "tcommon.h"

#include <string>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TNZCORE_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

// Qt's marker for text to translate, which lupdate finds in the source; the
// same definition as Qt's, for the code that does not include Qt.
#ifndef QT_TRANSLATE_NOOP
#define QT_TRANSLATE_NOOP(scope, x) x
#endif

//! Text the core shows to the user, before translation
//! (doc/nexttoonz_core_noqt.md, Q2 and step 7): the core says what to show,
//! the interface translates it (QCoreApplication::translate(context, source)
//! on the desktop). Text to translate is written
//!   TTranslatableText("Context", QT_TRANSLATE_NOOP("Context", "Source"))
//! so that lupdate extracts it as before; text that is not to be translated
//! (names from files or libraries) is TTranslatableText::untranslated(...).
struct TTranslatableText {
  std::string context;     //!< the translation context (a class name)
  std::string source;      //!< the text, in UTF-8
  std::string comment;     //!< which of several texts with this source, if any
  bool translate = false;  //!< whether the interface translates it

  TTranslatableText() {}
  TTranslatableText(const char* context_, const char* source_)
      : context(context_), source(source_), translate(true) {}

  static TTranslatableText untranslated(const std::string& text) {
    TTranslatableText t;
    t.source = text;
    return t;
  }
};

//! ONLY for text the core translates in order to STORE it: in data (a new
//! palette's first page name, which is saved with the palette), and in the
//! names of the image writers' properties, which updateTranslation() sets
//! once (Tiio::updateFileWritersPropertiesTranslation(), decision Q14-A of
//! doc/nexttoonz_core_noqt.md; they were translated with tr() there
//! before). The text translated through the current translator. Other text
//! that is only shown is translated by the interface, never through this.
DVAPI std::wstring translateForData(const TTranslatableText& text);

//! The one place that translator comes from: sets it and returns the one it
//! replaces; nullptr restores the core's own, the source text as it is (so
//! that a new palette's page is "colors" until a program sets a translator).
//! The desktop's is QCoreApplication::translate (tnzqt).
typedef std::wstring (*DataTranslator)(const TTranslatableText& text);
DVAPI DataTranslator setDataTranslator(DataTranslator translator);

//! For text the core hands to the interface already translated, as a
//! string (the history texts of the undos, messages returned to the
//! caller), where it called tr() before step 17e of
//! doc/nexttoonz_core_noqt.md. Written with QT_TRANSLATE_NOOP at the call,
//! in the same context tr() had, so that lupdate extracts it as before:
//!   uiText("QObject", QT_TRANSLATE_NOOP("QObject", "Rename Fx : %1 > %2"))
//! The translator is the interface's: QCoreApplication::translate on the
//! desktop (tnzqt); the source text until a program sets one.
DVAPI std::wstring translateForInterface(const TTranslatableText& text);

inline std::wstring uiText(const char* context, const char* source,
                           const char* comment = "") {
  TTranslatableText text(context, source);
  text.comment = comment;
  return translateForInterface(text);
}

typedef std::wstring (*InterfaceTranslator)(const TTranslatableText& text);
DVAPI InterfaceTranslator setInterfaceTranslator(InterfaceTranslator translator);

//! \p text with %1, %2, ... replaced by the arguments one after the other,
//! as a chain of QString::arg() calls did: each argument replaces every
//! occurrence of the lowest-numbered placeholder left in the text (so a
//! placeholder that an earlier argument brought in is replaced too). Each
//! argument is taken as QString::fromStdWString took it.
DVAPI std::wstring withArgs(std::wstring text,
                            const std::vector<std::wstring>& args);

#endif
