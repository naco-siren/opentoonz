// The order of frame letters on Linux, Qt's against the C library's (step
// 20a of doc/nexttoonz_core_noqt.md, decision Q9). In the build with Qt
// TFrameId::compareLetters asks QString::localeAwareCompare there (ICU; since
// step 20e TnzQt::installServices() sets it); without Qt it asks wcscoll. Q9 accepts that the order of letters which
// differ in case or are not ASCII may change, and asks for the difference to
// be measured: in the C and en_US locales there is none. They do differ for
// a locale the system has not generated: ICU brings its own rules, the C
// library falls back on code points. (macOS asks CoreFoundation in both
// builds: TFrameId.LetterOrderIsPinned.)
//
// Run in the environment's locale, and by ctest once more in en_US.UTF-8.

#include <gtest/gtest.h>

#include "tfilepath.h"

#include <clocale>
#include <cwchar>
#include <string>
#include <vector>

#ifdef __linux__

namespace {

int sign(int x) { return (x > 0) - (x < 0); }

// What tfilepath.cpp does on Linux without Qt.
int withoutQt(const std::wstring& a, const std::wstring& b) {
  int result = std::wcscoll(a.c_str(), b.c_str());
  return result != 0 ? result : a.compare(b);
}

// QCoreApplication sets the environment's locale in every program.
class EnvironmentLocale {
  std::string m_saved;
  const char* m_set;

public:
  EnvironmentLocale()
      : m_saved(std::setlocale(LC_COLLATE, nullptr))
      , m_set(std::setlocale(LC_COLLATE, "")) {}
  ~EnvironmentLocale() { std::setlocale(LC_COLLATE, m_saved.c_str()); }
  bool exists() const { return m_set != nullptr; }
};

void expectSameOrder(const std::vector<std::wstring>& letters) {
  int pairs = 0, differ = 0;
  for (const std::wstring& a : letters)
    for (const std::wstring& b : letters) {
      ++pairs;
      if (sign(TFrameId::compareLetters(a, b)) != sign(withoutQt(a, b)))
        ++differ;
    }
  EXPECT_EQ(differ, 0) << "of " << pairs << " pairs, LC_COLLATE "
                       << std::setlocale(LC_COLLATE, nullptr);
}

}  // namespace

TEST(FrameLettersQt, AsciiLettersAsTheCLibrary) {
  EnvironmentLocale locale;
  if (!locale.exists())
    GTEST_SKIP() << "the environment's locale is not installed";
  std::vector<std::wstring> letters;
  for (wchar_t x : std::wstring(L"abcmyzABCMYZ")) {
    letters.push_back(std::wstring(1, x));
    for (wchar_t y : std::wstring(L"abcmyzABCMYZ"))
      letters.push_back(std::wstring{x, y});
  }
  expectSameOrder(letters);
}

TEST(FrameLettersQt, OtherLettersAsTheCLibrary) {
  EnvironmentLocale locale;
  if (!locale.exists())
    GTEST_SKIP() << "the environment's locale is not installed";
  std::vector<std::wstring> latin, eastAsian;
  for (wchar_t x : std::wstring(L"abeostzABEOSTZàäéÉèöÖß"
                                L"ñÑøæ"))
    latin.push_back(std::wstring(1, x));
  for (wchar_t x : std::wstring(L"aZあいアイん一二山川甲"
                                L"乙"))
    eastAsian.push_back(std::wstring(1, x));
  expectSameOrder(latin);
  expectSameOrder(eastAsian);
}

#endif
