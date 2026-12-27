#pragma once

#ifndef TYPETOOLTEXT_H
#define TYPETOOLTEXT_H

// The texts the type tool remembers: the one being written and the ones
// placed before, with their fonts, kept in typetool.ini.

#include "tcommon.h"
#include "ttextoutlines.h"

#include <string>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TNZTOOLS_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

namespace TypeToolText {

const int cTextHistoryLimit = 20;

enum class TypeToolTextFormat { PlainText, Markdown };

struct TypeToolFontSettings {
  std::wstring family;
  std::wstring style;
  std::wstring size;
};

struct TypeToolTextEntry {
  std::wstring source;
  TypeToolTextFormat format     = TypeToolTextFormat::PlainText;
  bool preserveSourceLineBreaks = true;
  TypeToolFontSettings font;
};

DVAPI std::wstring textFormatName(TypeToolTextFormat format);
DVAPI TypeToolTextFormat textFormatFromName(const std::wstring &name);
//! With '\n' at the ends of the lines.
DVAPI std::wstring normalizedText(const std::wstring &text);
DVAPI bool sameTextEntry(const TypeToolTextEntry &first,
                         const TypeToolTextEntry &second);
//! The size \p text says, 1 to 1000, or 0.
DVAPI int fontSizeFrom(const std::wstring &text);

//! \p entry, for TTextOutlines::Service::layOut().
DVAPI TTextOutlines::Document outlineDocument(const TypeToolTextEntry &entry,
                                              bool vertical);

//! What the tool shares with the window of its history.
class DVAPI TypeToolTextHistory {
  bool m_loaded  = false;
  bool m_enabled = false;
  TypeToolTextEntry m_draft;
  std::vector<TypeToolTextEntry> m_entries;

  void saveHistory() const;

public:
  void load();

  bool isEnabled() const { return m_enabled; }
  const TypeToolTextEntry &draft() const { return m_draft; }
  const std::vector<TypeToolTextEntry> &entries() const { return m_entries; }

  void setEnabled(bool enabled);

  void setDraftSource(const std::wstring &text);
  void setDraftFont(const TypeToolFontSettings &font) { m_draft.font = font; }
  void setDraft(const TypeToolTextEntry &entry);
  void saveDraft() const;

  //! The draft with another text, in front of the others.
  void addEntry(const std::wstring &sourceText);
  void removeEntry(int index);
  void clear();
  void setEntries(const std::vector<TypeToolTextEntry> &entries);
};

}  // namespace TypeToolText

#endif
