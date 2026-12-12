// The services a program has in the build with Qt (step 20a of
// doc/nexttoonz_core_noqt.md): Qt's, behind every seam of the core, with
// nothing installed by the program. Step 20e makes them services each
// program installs at the start of its main(); they must then still all be
// there, and this list says which. What each does is tested elsewhere
// (test_tkeyvaluestore_qt, test_ttranslatabletext_qt, test_text_service,
// test_sound_column_format, test_scrub_player, test_level_format_patterns,
// test_psd_layer_names, test_tcontenthistory_qt, ...); here only that it is
// Qt's and not the core's own.

#include <gtest/gtest.h>

#include "../../common/tcontenthistorydate.h"
#include "tfilepath.h"
#include "tkeyvaluestore.h"
#include "tnotanimatableparam.h"
#include "toonz/cleanupparameters.h"
#include "toonz/preferences.h"
#include "tpalette.h"
#include "tsystem.h"
#include "ttextservice.h"
#include "ttranslatabletext.h"
#include "tundo.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QFont>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextCodec>
#include <QTranslator>

// tsystem_qt.cpp
bool showDocumentWithQt(const TFilePath& path);

namespace {

// The name of the first page of the palette in CleanupParameters'
// GlobalParameters, a global object of toonzlib, before main().
const std::wstring pageNameBeforeMain =
    CleanupParameters::GlobalParameters.m_cleanupPalette
        ? CleanupParameters::GlobalParameters.m_cleanupPalette->getPage(0)
              ->getName()
        : std::wstring(L"(no palette)");

class Marked final : public QTranslator {
public:
  QString translate(const char*, const char* source, const char*,
                    int) const override {
    return QString("<%1>").arg(source);
  }
  bool isEmpty() const override { return false; }
};

class Translated {
  Marked m_translator;

public:
  Translated() { QCoreApplication::installTranslator(&m_translator); }
  ~Translated() { QCoreApplication::removeTranslator(&m_translator); }
};

class Nothing final : public TUndo {
public:
  void undo() const override {}
  void redo() const override {}
  int getSize() const override { return 0; }
};

}  // namespace

TEST(DesktopServices, SettingsGoThroughQSettings) {
  QTemporaryDir dir;
  const QString path = dir.filePath("a.ini");
  {
    std::unique_ptr<TKeyValueStore> store =
        TKeyValueStore::open(TFilePath(path.toStdWString()));
    store->setStringValue("key", L"value");
    store->sync();
  }
  EXPECT_EQ(QSettings(path, QSettings::IniFormat).value("key").toString(),
            QString("value"));
}

TEST(DesktopServices, TextIsTranslatedByQt) {
  Translated translated;
  EXPECT_EQ(translateForData(TTranslatableText("Context", "text")), L"<text>");
  EXPECT_EQ(translateForInterface(TTranslatableText("Context", "text")),
            L"<text>");
  EXPECT_EQ(Nothing().getHistoryString(), L"<Unidentified Action>");
}

// The only seam of the core used before main(), on macOS and in the whole
// application (measured at step 20a): palettes that are global objects name
// their first page. No translator is installed by then, so it is the source
// text; a program that installs Qt's translation in main() changes nothing.
TEST(DesktopServices, PalettesMadeBeforeMainHaveTheSourceText) {
  Translated translated;
  EXPECT_EQ(pageNameBeforeMain, L"colors");
  EXPECT_EQ(TPaletteP(new TPalette())->getPage(0)->getName(), L"<colors>");
}

TEST(DesktopServices, TextAndFontsAreQts) {
  EXPECT_NE(TTextService::service(), nullptr);
  EXPECT_EQ(TFontParam().getValue(), QFont().toString().toStdWString());
}

TEST(DesktopServices, FoldersAndDocumentsAreQts) {
  EXPECT_EQ(TSystem::setShowDocumentService(nullptr), &showDocumentWithQt);
  const std::vector<std::wstring> folders =
      TSystem::standardLocations(TSystem::StandardLocation::Documents);
  const QStringList expected =
      QStandardPaths::standardLocations(QStandardPaths::DocumentsLocation);
  ASSERT_EQ(int(folders.size()), expected.size());
  for (int i = 0; i < expected.size(); ++i)
    EXPECT_EQ(folders[i], expected[i].toStdWString());
}

TEST(DesktopServices, DatesAndShiftJisAreQts) {
  const QDateTime date(QDate(2026, 12, 2), QTime(3, 4));
  EXPECT_EQ(TContentHistoryDate::format(date.toMSecsSinceEpoch()),
            date.toString("dd MMM yy   hh:mm").toStdWString());
  const std::string bytes = "\x83\x41\x83\x93\x8e\x52\x7e\x5c";
  EXPECT_EQ(fromShiftJis(bytes), QTextCodec::codecForName("SJIS")
                                     ->toUnicode(bytes.c_str())
                                     .toStdWString());
}

// A pattern only PCRE reads: std::regex refuses the lookbehind.
TEST(DesktopServices, LevelFormatsAreMatchedByQt) {
  Preferences::LevelFormat format(L"name");
  format.m_pathFormat = L".*(?<=_final)\\.png";
  EXPECT_TRUE(format.matches(TFilePath(L"a_final.png")));
  EXPECT_FALSE(format.matches(TFilePath(L"a.png")));
  EXPECT_FALSE(
      Preferences::matchesWithStdRegex(L".*(?<=_final)\\.png", L"a_final.png"));
}
