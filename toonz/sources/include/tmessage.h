#pragma once

#ifndef TMESSAGE_INCLUDED
#define TMESSAGE_INCLUDED

#include "tcommon.h"
#include "ttranslatabletext.h"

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

//! A message the core gives the user: a warning when a file cannot be
//! saved, an error from a codec (step 13c of doc/nexttoonz_core_noqt.md).
//! The core does not show it; it hands it to the message sink, which the
//! program sets. Before 13c this went through TMsgCore (Qt, TCP), which is
//! now on the program's side.
//!
//! The text is translated by whoever shows it, as TTranslatableText says;
//! %1, %2, ... in it are replaced by the arguments, in order, after the
//! translation (as QString::arg did where the text used to be built). An
//! argument is translated too when it says so: a message that used to be a
//! translated piece joined to a name is the template "%1%2" (untranslated)
//! with the two pieces as arguments, and every piece keeps its translation.
struct TMessage {
  enum Level { Info, Warning, Error };

  Level level = Info;
  TTranslatableText text;               //!< may contain %1 to %9
  std::vector<TTranslatableText> args;  //!< for %1, %2, ...

  TMessage() {}
  TMessage(Level level_, const TTranslatableText &text_,
           std::vector<TTranslatableText> args_ = {})
      : level(level_), text(text_), args(std::move(args_)) {}
};

//! An argument that is not translated (a name, a path, a number), UTF-8.
inline TTranslatableText messageArg(const std::string &utf8) {
  return TTranslatableText::untranslated(utf8);
}

//! The message's text untranslated, with the arguments in place.
DVAPI std::string messagePlainText(const TMessage &message);

//! Where messages go. The default sink writes "Warning: <text>" (or "Info",
//! "Error") and a new line to standard error, untranslated.
typedef void (*TMessageSink)(const TMessage &message);

//! The one place the sink comes from: sets it and returns the one it
//! replaces; nullptr restores the default.
DVAPI TMessageSink setMessageSink(TMessageSink sink);

//! Gives the message to the sink.
DVAPI void reportMessage(const TMessage &message);

inline void reportInfo(const TTranslatableText &text,
                       std::vector<TTranslatableText> args = {}) {
  reportMessage(TMessage(TMessage::Info, text, std::move(args)));
}
inline void reportWarning(const TTranslatableText &text,
                          std::vector<TTranslatableText> args = {}) {
  reportMessage(TMessage(TMessage::Warning, text, std::move(args)));
}
inline void reportError(const TTranslatableText &text,
                        std::vector<TTranslatableText> args = {}) {
  reportMessage(TMessage(TMessage::Error, text, std::move(args)));
}

#endif
