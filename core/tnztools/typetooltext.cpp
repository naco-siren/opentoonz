#include "typetooltext.h"

#include "tkeyvaluestore.h"
#include "toonz/toonzfolders.h"

#include <algorithm>
#include <cwctype>
#include <memory>

namespace TypeToolText {

namespace {

std::unique_ptr<TKeyValueStore> openSettings() {
  std::unique_ptr<TKeyValueStore> settings = TKeyValueStore::open(
      ToonzFolder::getMyModuleDir() + TFilePath("typetool.ini"));
  settings->useUtf8();
  return settings;
}

// "group/" or "array/number/", from 1
TypeToolTextEntry readEntry(const TKeyValueStore &values,
                            const std::string &group) {
  TypeToolTextEntry entry;
  entry.source = normalizedText(
      values.stringValue(group + "Source", values.stringValue(group + "Text")));
  entry.format =
      textFormatFromName(values.stringValue(group + "Format", L"PlainText"));
  entry.preserveSourceLineBreaks =
      values.boolValue(group + "PreserveLineBreaks", true);
  entry.font.family = values.stringValue(group + "FontFamily");
  entry.font.style  = values.stringValue(group + "FontStyle");
  entry.font.size   = values.stringValue(group + "FontSize");
  return entry;
}

void writeEntry(TKeyValueStore &values, const std::string &group,
                const TypeToolTextEntry &entry) {
  values.remove(group + "Text");
  values.setStringValue(group + "Source", entry.source);
  values.setStringValue(group + "Format", textFormatName(entry.format));
  values.setStringValue(group + "PreserveLineBreaks",
                        entry.preserveSourceLineBreaks ? L"true" : L"false");
  values.setStringValue(group + "FontFamily", entry.font.family);
  values.setStringValue(group + "FontStyle", entry.font.style);
  values.setStringValue(group + "FontSize", entry.font.size);
}

// (A group that is called General, [%General] in the file.)
void writeHeader(TKeyValueStore &values) {
  values.setIntValue("General/Version", 3);
  values.setIntValue("General/HistoryLimit", cTextHistoryLimit);
}

}  // namespace

//-----------------------------------------------------------------------------

std::wstring textFormatName(TypeToolTextFormat format) {
  return format == TypeToolTextFormat::Markdown ? L"Markdown" : L"PlainText";
}

TypeToolTextFormat textFormatFromName(const std::wstring &name) {
  std::wstring lower = name;
  for (wchar_t &c : lower)
    if (c >= L'A' && c <= L'Z') c += L'a' - L'A';
  return lower == L"markdown" ? TypeToolTextFormat::Markdown
                              : TypeToolTextFormat::PlainText;
}

std::wstring normalizedText(const std::wstring &text) {
  std::wstring out;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] != L'\r')
      out += text[i];
    else if (i + 1 == text.size() || text[i + 1] != L'\n')
      out += L'\n';
  }
  return out;
}

bool sameTextEntry(const TypeToolTextEntry &first,
                   const TypeToolTextEntry &second) {
  return first.source == second.source && first.format == second.format &&
         first.preserveSourceLineBreaks == second.preserveSourceLineBreaks &&
         first.font.family == second.font.family &&
         first.font.style == second.font.style &&
         first.font.size == second.font.size;
}

int fontSizeFrom(const std::wstring &text) {
  size_t from = 0, to = text.size();
  while (from < to && std::iswspace(text[from])) ++from;
  while (from < to && std::iswspace(text[to - 1])) --to;
  if (from < to && text[from] == L'+') ++from;
  if (from == to) return 0;
  int size = 0;
  for (; from < to; ++from) {
    if (text[from] < L'0' || text[from] > L'9') return 0;
    size = 10 * size + (text[from] - L'0');
    if (size > 1000) return 0;
  }
  return size;
}

TTextOutlines::Document outlineDocument(const TypeToolTextEntry &entry,
                                        bool vertical) {
  TTextOutlines::Document document;
  document.source             = entry.source;
  document.markdown           = entry.format == TypeToolTextFormat::Markdown;
  document.preserveLineBreaks = entry.preserveSourceLineBreaks;
  document.family             = entry.font.family;
  document.style              = entry.font.style;
  if (const int size = fontSizeFrom(entry.font.size)) document.size = size;
  document.vertical = vertical;
  return document;
}

//-----------------------------------------------------------------------------

void TypeToolTextHistory::load() {
  if (m_loaded) return;
  m_loaded = true;

  const std::unique_ptr<TKeyValueStore> values = openSettings();
  m_enabled = values->boolValue("General/EditorEnabled", false);
  m_draft   = readEntry(*values, "Draft/");

  const int count = values->intValue("History/size", 0);
  for (int i = 1; i <= count && (int)m_entries.size() < cTextHistoryLimit;
       ++i) {
    const TypeToolTextEntry entry =
        readEntry(*values, "History/" + std::to_string(i) + "/");
    const bool duplicate = std::any_of(
        m_entries.begin(), m_entries.end(),
        [&](const TypeToolTextEntry &e) { return sameTextEntry(e, entry); });
    if (!entry.source.empty() && !duplicate) m_entries.push_back(entry);
  }
}

void TypeToolTextHistory::saveHistory() const {
  const std::unique_ptr<TKeyValueStore> values = openSettings();
  writeHeader(*values);
  // Entries that are gone do not stay in the file.
  values->remove("History");
  values->setIntValue("History/size", (int)m_entries.size());
  for (size_t i = 0; i < m_entries.size(); ++i)
    writeEntry(*values, "History/" + std::to_string(i + 1) + "/", m_entries[i]);
  values->sync();
}

void TypeToolTextHistory::setEnabled(bool enabled) {
  load();
  if (m_enabled == enabled) return;
  m_enabled = enabled;

  const std::unique_ptr<TKeyValueStore> values = openSettings();
  writeHeader(*values);
  values->setStringValue("General/EditorEnabled",
                         m_enabled ? L"true" : L"false");
  values->sync();
}

void TypeToolTextHistory::setDraftSource(const std::wstring &text) {
  m_draft.source = normalizedText(text);
}

void TypeToolTextHistory::setDraft(const TypeToolTextEntry &entry) {
  m_draft        = entry;
  m_draft.source = normalizedText(m_draft.source);
}

void TypeToolTextHistory::saveDraft() const {
  const std::unique_ptr<TKeyValueStore> values = openSettings();
  writeHeader(*values);
  writeEntry(*values, "Draft/", m_draft);
  values->sync();
}

void TypeToolTextHistory::addEntry(const std::wstring &sourceText) {
  TypeToolTextEntry entry = m_draft;
  entry.source            = normalizedText(sourceText);
  if (entry.source.empty()) return;
  m_entries.erase(std::remove_if(m_entries.begin(), m_entries.end(),
                                 [&](const TypeToolTextEntry &e) {
                                   return sameTextEntry(e, entry);
                                 }),
                  m_entries.end());
  m_entries.insert(m_entries.begin(), entry);
  if ((int)m_entries.size() > cTextHistoryLimit)
    m_entries.resize(cTextHistoryLimit);
  saveHistory();
}

void TypeToolTextHistory::removeEntry(int index) {
  if (index < 0 || index >= (int)m_entries.size()) return;
  m_entries.erase(m_entries.begin() + index);
  saveHistory();
}

void TypeToolTextHistory::clear() {
  m_entries.clear();
  saveHistory();
}

void TypeToolTextHistory::setEntries(
    const std::vector<TypeToolTextEntry> &entries) {
  m_entries = entries;
  if ((int)m_entries.size() > cTextHistoryLimit)
    m_entries.resize(cTextHistoryLimit);
  saveHistory();
}

}  // namespace TypeToolText
