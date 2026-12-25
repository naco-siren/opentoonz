// The translators of the text the core stores in data or hands to the
// interface (ttranslatabletext.h, doc/nexttoonz_core_noqt.md step 7): none
// until a program sets one. The desktop's is in
// tnzqt/ttranslatabletext_qt.cpp.

#include "ttranslatabletext.h"
#include "tconvert.h"

#include <atomic>

namespace {

// the source as QString::fromUtf8 read it
std::wstring sourceAsItIs(const TTranslatableText& text) {
  return ::to_wstring(text.source);
}

std::atomic<DataTranslator> currentTranslator{nullptr};

}  // namespace

std::wstring translateForData(const TTranslatableText& text) {
  if (!text.translate) return sourceAsItIs(text);
  DataTranslator t = currentTranslator.load();
  return (t ? t : &sourceAsItIs)(text);
}

DataTranslator setDataTranslator(DataTranslator translator) {
  DataTranslator previous = currentTranslator.exchange(translator);
  return previous ? previous : &sourceAsItIs;
}

//------------------------------------------------------------------------------
// The interface's translator (step 17e).

namespace {
std::atomic<InterfaceTranslator> currentInterfaceTranslator{nullptr};
}  // namespace

std::wstring translateForInterface(const TTranslatableText& text) {
  if (!text.translate) return sourceAsItIs(text);
  InterfaceTranslator t = currentInterfaceTranslator.load();
  return (t ? t : &sourceAsItIs)(text);
}

InterfaceTranslator setInterfaceTranslator(InterfaceTranslator translator) {
  InterfaceTranslator previous = currentInterfaceTranslator.exchange(translator);
  return previous ? previous : &sourceAsItIs;
}

std::wstring withArgs(std::wstring text, const std::vector<std::wstring>& args) {
  for (const std::wstring& a : args) text = argAsQString(text, a);
  return text;
}
