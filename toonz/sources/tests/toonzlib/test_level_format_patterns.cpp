// The level formats' path patterns under the two regular expression
// engines (step 15a of doc/nexttoonz_core_noqt.md, decision Q15-C).
//
// Preferences matches a level's path against each format's pattern with
// QRegularExpression (PCRE), case-insensitively, and takes it only when
// the first match found spans the whole path. Without Qt the same is to be
// done with std::regex (ECMAScript): search from the first character, the
// match must span the whole path. Every pattern the program itself ships
// (the built-in formats, the one of an empty format, the PNG one older
// versions wrote) must give the same answer under both, on every path
// here. Only patterns a user writes with PCRE-only syntax may differ.
//
// stdMatches() is the reference for the code without Qt; step 15c puts the
// real one in its place.

#include <gtest/gtest.h>

#include "tconvert.h"
#include "tfilepath.h"
#include "toonz/preferences.h"

#include <QRegularExpression>

#include <regex>
#include <string>
#include <vector>

namespace {

// The patterns of the program: Preferences' two built-in formats, the one
// of a new (empty) format, and the PNG format of before V1.5 that is still
// recognised when read.
const std::vector<std::wstring> kProgramPatterns = {
    L".+[0-9]{4,4}\\.tga",
    L"..*\\.psd",
    L".*",
    L"..*\\.png",
};

// Patterns of the kind users write, in the syntax both engines share.
const std::vector<std::wstring> kUserPatterns = {
    L".+_v[0-9]+\\.tif",
    L".*/scan/[^/]*\\.(tif|tiff)",
    L"a|ab",  // alternation: the first alternative is taken first by both
    L".*%.*",
};

const std::vector<std::wstring> kPaths = {
    L"scan0001.tga",
    L"A0001.TGA",
    L"x.tga",
    L"0001.tga",
    L"abc12345.tga",
    L"/project/drawings/scan0001.tga",
    L"/project/drawings/scan001.tga",
    L"/project/drawings/scan0001.tga.bak",
    L"/projects/日本語/レイアウト0042.tga",
    L"C:/Users/名前/scan0001.Tga",
    L"scene.psd",
    L".psd",
    L"a.psd",
    L"a.PSD",
    L"a.Psd",
    L"/dir.psd/a.png",
    L"/p/a.psd.bak",
    L"a.png",
    L"a..png",
    L"my level..png",
    L"my level.0001.png",
    L"/p/ПРИВЕТ.PNG",
    L"/p/x.pngx",
    L"/p/x_v12.tif",
    L"/p/x_v.tif",
    L"/p/scan/x.TIFF",
    L"/p/scan/sub/x.tif",
    L"a",
    L"ab",
    L"100%.tif",
    L"",
};

// QRegularExpression as Preferences::LevelFormat::matches uses it.
bool qtMatches(const std::wstring &pattern, const std::wstring &path) {
  Preferences::LevelFormat lf;
  lf.m_pathFormat = QRegularExpression(QString::fromStdWString(pattern),
                                       QRegularExpression::CaseInsensitiveOption);
  return lf.matches(TFilePath(path));
}

// std::regex the same way: from the first character, the match must span
// the whole path; an invalid pattern matches nothing.
bool stdMatches(const std::wstring &pattern, const std::wstring &path) {
  try {
    const std::wregex re(pattern, std::regex_constants::ECMAScript |
                                      std::regex_constants::icase);
    const std::wstring subject = TFilePath(path).getWideString();
    std::wsmatch m;
    return std::regex_search(subject, m, re,
                             std::regex_constants::match_continuous) &&
           m.length(0) == (std::ptrdiff_t)subject.size();
  } catch (const std::regex_error &) {
    return false;
  }
}

void expectSameAnswers(const std::vector<std::wstring> &patterns) {
  for (const std::wstring &pattern : patterns)
    for (const std::wstring &path : kPaths)
      EXPECT_EQ(qtMatches(pattern, path), stdMatches(pattern, path))
          << "pattern " << ::to_string(pattern) << ", path "
          << ::to_string(path);
}

}  // namespace

TEST(LevelFormatPatterns, TheProgramsPatternsMatchTheSameUnderBothEngines) {
  expectSameAnswers(kProgramPatterns);
}

TEST(LevelFormatPatterns, CommonUserPatternsMatchTheSameUnderBothEngines) {
  expectSameAnswers(kUserPatterns);
}

// A few answers spelled out, so that "the same" is not "the same and wrong".
TEST(LevelFormatPatterns, TheBuiltInFormatsTakeWhatTheyShould) {
  EXPECT_TRUE(qtMatches(L".+[0-9]{4,4}\\.tga", L"A0001.TGA"));
  EXPECT_FALSE(qtMatches(L".+[0-9]{4,4}\\.tga", L"0001.tga"));
  EXPECT_FALSE(qtMatches(L".+[0-9]{4,4}\\.tga", L"scan001.tga"));
  EXPECT_TRUE(qtMatches(L"..*\\.psd", L"a.PSD"));
  EXPECT_FALSE(qtMatches(L"..*\\.psd", L".psd"));
  EXPECT_FALSE(qtMatches(L"..*\\.psd", L"/p/a.psd.bak"));
  EXPECT_TRUE(qtMatches(L".*", L""));
  // the first match must span the path: "a" is found first in "ab"
  EXPECT_FALSE(qtMatches(L"a|ab", L"ab"));
  EXPECT_FALSE(stdMatches(L"a|ab", L"ab"));
}

// An invalid pattern (a user's) matches nothing, in both; std::regex
// throws on it and the code without Qt must catch that.
TEST(LevelFormatPatterns, AnInvalidPatternMatchesNothing) {
  for (const std::wstring &pattern : {std::wstring(L"("), std::wstring(L"[a-"),
                                      std::wstring(L"*.tif")}) {
    EXPECT_THROW(std::wregex(pattern, std::regex_constants::ECMAScript),
                 std::regex_error)
        << ::to_string(pattern);
    for (const std::wstring &path : kPaths) {
      EXPECT_FALSE(qtMatches(pattern, path)) << ::to_string(pattern);
      EXPECT_FALSE(stdMatches(pattern, path)) << ::to_string(pattern);
    }
  }
}
