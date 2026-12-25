// The studio palettes' table of global ids to paths, palette_paths.ini
// (step 17a of doc/nexttoonz_core_noqt.md, for 17e, which writes it through
// TKeyValueStore instead of QSettings directly): the bytes of the file after
// entries are added, replaced and removed (ids and paths with spaces,
// punctuation, non-ASCII), and the lookup of a palette through it.
// Compared with data/studiopalette/*.txt.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tconvert.h"
#include "tfilepath.h"
#include "tpalette.h"
#include "tsystem.h"
#include "toonz/studiopalette.h"

#include <fstream>
#include <iterator>
#include <string>

using nexttoonz_test::expectPinnedText;

namespace {

std::string bytesOf(const TFilePath &fp) {
  std::ifstream in(::to_string(fp.getWideString()), std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in),
                     std::istreambuf_iterator<char>());
}

}  // namespace

TEST(StudioPaletteTable, TheFileAndTheLookup) {
  StudioPalette *sp       = StudioPalette::instance();
  const TFilePath globals = sp->getLevelPalettesRoot();
  const TFilePath root    = globals.getParentDir();
  const TFilePath table   = root + "palette_paths.ini";
  if (TFileStatus(table).doesExist()) TSystem::deleteFile(table);
  TSystem::mkDir(globals + "sub dir");

  std::string text;
  sp->addEntry(L"plain", globals + "a.tpl");
  sp->addEntry(L"with space", globals + "sub dir" + L"パレット, 1.tpl");
  sp->addEntry(L"a=b;c", globals + "sub dir" + "c=d.tpl");
  sp->addEntry(L"日本語", globals + "nihon \"go\".tpl");
  sp->addEntry(L"plain", globals + "sub dir" + "a2.tpl");  // replaced
  sp->addEntry(L"outside", TFilePath("/elsewhere/x.tpl"));  // not under root
  text += "> added\n" + bytesOf(table);
  sp->removeEntry(L"a=b;c");
  text += "> removed a=b;c\n" + bytesOf(table);

  // A palette found through the table: its file holds the global id.
  const TFilePath found = globals + "sub dir" + "look up.tpl";
  {
    TPaletteP p = new TPalette();
    p->setGlobalName(L"lookup-id");
    sp->save(found, p.getPointer());
  }
  sp->addEntry(L"lookup-id", found);
  sp->onProjectSwitched();  // reads the table
  EXPECT_EQ(sp->getPalettePath(L"lookup-id"), found);
  // a stale entry (no such file) is dropped from the file when looked up
  EXPECT_EQ(sp->getPalettePath(L"日本語"), TFilePath());
  text += "> looked up\n" + bytesOf(table);
  expectPinnedText("studiopalette", "table", text);
}
