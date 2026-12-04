// The fixed regular expressions of toonzlib, pinned as tables (step 17a of
// doc/nexttoonz_core_noqt.md, for 17e, which matches them without
// QRegularExpression):
// - the frame of a cell in a saved xsheet column (txshlevelcolumn.cpp,
//   txshmeshcolumn.cpp: "^" + TFilePath::fidRegExpStr() + "$"), under the
//   four frame-suffix settings;
// - the "CM(hex)" compatibility mask in a level's creator string
//   (txshsimplelevel.cpp, checkCreatorString);
// - the three patterns that rank a level's hook files
//   (TXshSimpleLevel::getExistingHookFile).
// Until 17e the code under test here is a copy of toonzlib's, which is
// file-local; 17e makes the new functions public and this test calls them,
// with the tables unchanged. Compared with data/patterns/*.txt.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tfilepath.h"

#include <QRegularExpression>
#include <QString>

#include <string>
#include <vector>

using nexttoonz_test::expectPinnedText;

namespace {

// --- the copies of toonzlib's code (until 17e) ------------------------------

TFrameId cellFrameId(const QString &str) {
  if (str.isEmpty() || str == "-1") {
    return TFrameId::EMPTY_FRAME;
  } else if (str == "-" || str == "-2") {
    return TFrameId::NO_FRAME;
  }
  QString regExpStr = QString("^%1$").arg(TFilePath::fidRegExpStr());
  QRegularExpression rx(regExpStr);
  QRegularExpressionMatch match = rx.match(str);
  if (!match.hasMatch()) return TFrameId();
  if (match.captured(2).isEmpty())
    return TFrameId(match.captured(1).toInt());
  else
    return TFrameId(match.captured(1).toInt(), match.captured(2));
}

int creatorMask(const QString &creator) {
  int mask = 0;
  if (!creator.isEmpty()) {
    QRegularExpression rx(R"(CM\([0-9A-Fa-f]*\))");
    QRegularExpressionMatch match = rx.match(creator);
    if (match.hasMatch()) {
      QString v = match.captured(0);
      if (v.length() > 4) {
        v       = v.mid(3, v.length() - 4);
        bool ok = true;
        mask    = v.toInt(&ok, 16);
      }
    }
  }
  return mask;
}

int hookFilePattern(const QString &fp) {
  static const QRegularExpression pattern[3] = {
      QRegularExpression(R"(.*\.\.?.+\.xml$)"),
      QRegularExpression(R"(.*\.xml$)"), QRegularExpression(R"(.*\.\.?xml$)")};
  for (int p = 0; p != 3; ++p)
    if (pattern[p].match(fp).hasMatch()) return p;
  return -1;
}

// ----------------------------------------------------------------------------

std::string describe(const TFrameId &fid) {
  if (fid == TFrameId::EMPTY_FRAME) return "EMPTY";
  if (fid == TFrameId::NO_FRAME) return "NO_FRAME";
  return std::to_string(fid.getNumber()) + " [" +
         QString::fromStdWString(fid.getLetterW()).toStdString() + "] " +
         fid.expand();
}

}  // namespace

TEST(ToonzlibPatterns, CellFrameIds) {
  const std::vector<std::string> cells = {
      "", "-1", "-", "-2", "0", "1", "0001", "12", "1a", "1A", "1ab", "1abc",
      "1abcd", "01z", "1_a", "1.a", "1 a", "a1", "1-", "-3", "+1", "1a1",
      "１", "1é", "1日", "1ä", "1\"", "1,", "1;", "99999999999", "12345a",
      "007bond", "1\n", " 1"};
  struct Setting {
    bool standard, nonAlpha;
    int letters;
  };
  const std::vector<Setting> settings = {
      {true, false, 1}, {false, false, 0}, {false, false, 3}, {false, true, 0},
      {false, true, 2}};
  std::string text;
  for (const Setting &s : settings) {
    TFilePath::setFilePathProperties(s.standard, s.nonAlpha, s.letters, false);
    text += "> standard " + std::to_string(s.standard) + ", non-alphabet " +
            std::to_string(s.nonAlpha) + ", letters " +
            std::to_string(s.letters) + "\n";
    for (const std::string &c : cells)
      text += "  \"" + c + "\" -> " +
              describe(cellFrameId(QString::fromStdString(c))) + "\n";
  }
  TFilePath::setFilePathProperties(true, false, 1, false);  // the defaults
  expectPinnedText("patterns", "cellframeids", text);
}

TEST(ToonzlibPatterns, CreatorMasks) {
  const std::vector<std::string> creators = {
      "", "OpenToonz", "OpenToonz 1.7 CM(1)", "CM(ff)", "CM(FF)", "CM()",
      "CM(", "cm(1)", "x CM(12) y CM(34)", "CM(1g)", "CM(7fffffff)",
      "CM(80000000)", "CM(123456789)", "CM( 1)", "CM(0010)"};
  std::string text;
  for (const std::string &c : creators)
    text += "\"" + c + "\" -> " +
            std::to_string(creatorMask(QString::fromStdString(c))) + "\n";
  expectPinnedText("patterns", "creatormasks", text);
}

TEST(ToonzlibPatterns, HookFiles) {
  const std::vector<std::string> names = {
      "a.xml", "a.png.xml", "a..png.xml", "a_hooks.xml", "a..xml", "a.xml.bak",
      "xml", ".xml", "..xml", "a.XML", "a.png_hooks.xml", "dir/a.tlv.xml",
      "a.b.c.xml", "a\n.xml", "a.xmlx"};
  std::string text;
  for (const std::string &n : names)
    text += "\"" + n + "\" -> " +
            std::to_string(hookFilePattern(QString::fromStdString(n))) + "\n";
  expectPinnedText("patterns", "hookfiles", text);
}
