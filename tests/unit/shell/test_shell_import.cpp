// Files from elsewhere become levels of the scene (core/shell, ShellImport;
// section 11 of doc/nexttoonz_native_shell_tools.md): which of them belong
// together, what they are called in the project, and that nothing is left of
// what was cancelled or failed.

#include "shell_test_env.h"

#include "shell/shellimport.h"

#include "toonz/levelproperties.h"
#include "toonz/levelset.h"
#include "toonz/tcamera.h"
#include "toonz/toonzscene.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/txshcell.h"
#include "toonz/txshcolumn.h"
#include "toonz/txsheet.h"
#include "toonz/txshsimplelevel.h"

#include "tconvert.h"
#include "timage_io.h"
#include "trasterimage.h"
#include "tundo.h"

#include <cerrno>
#include <filesystem>
#include <fstream>
#include <set>
#include <thread>

namespace fs = std::filesystem;
using namespace shell_test;

namespace {

typedef ShellImport::Problem Problem;
typedef std::vector<std::string> Names;

class ShellImportTest : public ShellTest {
public:
  // pictures and drawings have a folder each in the project
  fs::path outside, pictures, drawings;
  std::set<std::string> before;
  std::vector<Problem> problems;

  void SetUp() override {
    ShellTest::SetUp();
    outside = toFs(scratch()) / "outside";
    fs::remove_all(outside);
    fs::create_directories(outside);
    pictures = folderOf(OVL_XSHLEVEL);
    drawings = folderOf(PLI_XSHLEVEL);
    ASSERT_NE(pictures, drawings);
    before = inProject();
  }
  void TearDown() override {
    asked.answer = DocumentHost::Answer::DontSave;
    document.newScene();
    app.setAsker(nullptr);
    // (the iPad's program runs all the tests on one project)
    for (const std::string &name : added())
      fs::remove(pictures / name), fs::remove(drawings / name);
    fs::remove_all(outside);
  }

  static fs::path toFs(const TFilePath &p) {
    return fs::u8path(::to_string(p.getWideString()));
  }
  static TFilePath path(const fs::path &p) {
    return TFilePath(::to_wstring(p.u8string()));
  }
  static std::set<std::string> filesIn(const fs::path &folder) {
    std::set<std::string> names;
    std::error_code e;
    for (fs::directory_iterator it(folder, e), end; !e && it != end; ++it)
      names.insert(it->path().filename().u8string());
    return names;
  }
  fs::path folderOf(int type) const {
    return toFs(scene()->decodeFilePath(
        scene()->getDefaultLevelPath(type, L"x").getParentDir()));
  }
  std::set<std::string> inProject() const {
    std::set<std::string> names = filesIn(pictures);
    for (const std::string &name : filesIn(drawings)) names.insert(name);
    return names;
  }
  //! What the import put into the project.
  Names added() const {
    Names names;
    for (const std::string &name : inProject())
      if (!before.count(name)) names.push_back(name);
    return names;
  }

  ToonzScene *scene() const { return app.getCurrentScene()->getScene(); }
  TUndoManager *history() const { return TUndoManager::manager(); }

  TFilePath png(const std::string &name, int lx = 20, int ly = 10,
                double dpi = 72) {
    const TFilePath file = path(outside / name);
    TRaster32P ras(lx, ly);
    ras->fill(TPixel32(200, 0, 0, 255));
    TRasterImageP image(ras);
    image->setDpi(dpi, dpi);
    TImageWriterP(file)->save(image);
    return file;
  }
  TFilePath text(const std::string &name, const std::string &content) {
    std::ofstream(outside / name, std::ios::binary) << content;
    return path(outside / name);
  }
  TFilePath fromProject(const std::string &name) {
    fs::copy_file(toFs(project()) / "drawings" / name, outside / name);
    return path(outside / name);
  }

  std::vector<ShellImport::Source> look(const std::vector<TFilePath> &files) {
    problems.clear();
    return ShellImport::look(files, problems);
  }
  Names framesOf(const ShellImport::Source &source) {
    Names names;
    for (const TFilePath &frame : source.frames)
      names.push_back(toFs(frame).filename().u8string());
    return names;
  }
  TCmdResult bring(const std::vector<TFilePath> &files) {
    ShellImport import(app, look(files));
    if (!import.start()) return TCmdResult::nothing();
    const TCmdResult result = import.finish();
    problems.insert(problems.end(), import.problems().begin(),
                    import.problems().end());
    return result;
  }

  std::string cells(int column, int rows) const {
    std::string all;
    for (int r = 0; r < rows; ++r) {
      const TXshCell cell = xsheet()->getCell(r, column);
      if (r) all += " ";
      all += cell.isEmpty() ? "-" : ::to_string(cell.m_level->getName());
      if (!cell.isEmpty() && !cell.getFrameId().isNoFrame())
        all += ":" + std::to_string(cell.getFrameId().getNumber());
    }
    return all;
  }
  TXshSimpleLevel *level(const std::wstring &name) const {
    TXshLevel *l = scene()->getLevelSet()->getLevel(name);
    return l ? l->getSimpleLevel() : nullptr;
  }
};

//-----------------------------------------------------------------------------

TEST_F(ShellImportTest, OneOfASequenceStandsForAllOfIt) {
  for (const char *name :
       {"shot.0001.png", "shot.0002.png", "shot.0010.png", "shot.0001.jpg",
        "other.0003.png", "shot_0003.png", "shot0004.png", "shot.png"})
    text(name, "");
  auto sources = look({path(outside / "shot.0002.png")});
  ASSERT_EQ(sources.size(), 1u);
  EXPECT_TRUE(sources[0].isToAsk);
  EXPECT_TRUE(sources[0].isWhole);
  EXPECT_EQ(framesOf(sources[0]),
            (Names{"shot.0001.png", "shot.0002.png", "shot.0010.png"}));
  // the only one of its kind
  sources = look({path(outside / "shot_0003.png")});
  ASSERT_EQ(sources.size(), 1u);
  EXPECT_FALSE(sources[0].isToAsk);
  EXPECT_EQ(framesOf(sources[0]), Names{"shot_0003.png"});
}

TEST_F(ShellImportTest, ChosenTogetherTheyAreThatAndNoMore) {
  for (int i = 1; i <= 5; ++i) text("a" + std::to_string(i) + ".png", "");
  const auto sources =
      look({path(outside / "a10.png"), path(outside / "a3.png"),
            path(outside / "a2.png"), path(outside / "a3.png")});
  ASSERT_EQ(sources.size(), 1u);
  EXPECT_FALSE(sources[0].isToAsk);
  EXPECT_EQ(framesOf(sources[0]), (Names{"a2.png", "a3.png"}));
  ASSERT_EQ(problems.size(), 1u);  // a10 is not there
  EXPECT_EQ(problems[0].reason, Problem::CannotRead);
}

TEST_F(ShellImportTest, TheNumbersMayBeWrittenInAnyWay) {
  for (const char *name : {"1.png", "2.png", "10.png", "0010.png"})
    text(name, "");
  auto sources = look({path(outside / "2.png")});
  ASSERT_EQ(sources.size(), 1u);
  EXPECT_EQ(framesOf(sources[0]).size(), 3u);
  EXPECT_EQ(framesOf(sources[0])[2].substr(0, 1),
            framesOf(sources[0])[2] == "10.png" ? "1" : "0");
  // the date and the time of a photo are no frame
  text("IMG_20261230101500.png", "");
  text("IMG_20261230101501.png", "");
  sources = look({path(outside / "IMG_20261230101500.png")});
  EXPECT_FALSE(sources[0].isToAsk);
}

TEST_F(ShellImportTest, WhatIsNotReadIsSaid) {
  text("a.heic", "x");
  fs::create_directories(outside / "folder.png");
  EXPECT_TRUE(
      look({path(outside / "a.heic"), path(outside / "folder.png")}).empty());
  ASSERT_EQ(problems.size(), 2u);
  EXPECT_EQ(problems[0].text(),
            L"\u201ca.heic\u201d was not imported: files of this kind cannot "
            L"be read yet.");
  EXPECT_EQ(problems[1].reason, Problem::IsFolder);
}

//-----------------------------------------------------------------------------

TEST_F(ShellImportTest, ASequenceIsCopiedAndPutIntoTheCells) {
  png("shot1.png"), png("shot2.png"), png("shot12.png");
  app.getCurrentFrame()->setFrame(2);
  ASSERT_TRUE(bring({path(outside / "shot1.png")}));
  EXPECT_TRUE(problems.empty());
  EXPECT_EQ(added(),
            (Names{"shot.0001.png", "shot.0002.png", "shot.0012.png"}));
  EXPECT_EQ(cells(0, 5), "- - shot:1 shot:2 shot:12");
  EXPECT_TRUE(document.isModified());
  EXPECT_EQ(filesIn(outside).size(), 3u);

  // one step back, and the files stay for the way forward
  history()->undo();
  EXPECT_EQ(cells(0, 5), "- - - - -");
  EXPECT_FALSE(level(L"shot"));
  EXPECT_EQ(added().size(), 3u);
  history()->redo();
  EXPECT_EQ(cells(0, 5), "- - shot:1 shot:2 shot:12");
}

TEST_F(ShellImportTest, OnlyTheChosenOne) {
  png("shot.0001.png"), png("shot.0002.png");
  auto sources = look({path(outside / "shot.0002.png")});
  ASSERT_TRUE(sources[0].isToAsk);
  sources[0].isWhole = false;
  ShellImport import(app, sources);
  ASSERT_TRUE(import.start());
  ASSERT_TRUE(import.finish());
  EXPECT_EQ(added(), Names{"shot-0002.png"});
  ASSERT_TRUE(level(L"shot-0002"));
  EXPECT_EQ(level(L"shot-0002")->getFrameCount(), 1);
}

TEST_F(ShellImportTest, ANumberThatIsNoFrame) {
  png("photo_2024.png"), png("v1.2.png");
  ASSERT_TRUE(bring({path(outside / "photo_2024.png")}));
  ASSERT_TRUE(bring({path(outside / "v1.2.png")}));
  EXPECT_EQ(added(), (Names{"photo-2024.png", "v1-2.png"}));
  ASSERT_TRUE(level(L"photo-2024"));
  EXPECT_EQ(level(L"photo-2024")->getFrameCount(), 1);
}

TEST_F(ShellImportTest, NumbersAloneAreCalledLikeTheirFolder) {
  fs::create_directories(outside / "walk");
  png("walk/0001.png"), png("walk/0002.png");
  ASSERT_TRUE(bring({path(outside / "walk" / "0001.png")}));
  EXPECT_EQ(added(), (Names{"walk.0001.png", "walk.0002.png"}));
}

TEST_F(ShellImportTest, ANameThatIsTakenIsLeftAlone) {
  png("a.png", 20, 10);
  ASSERT_TRUE(bring({path(outside / "a.png")}));
  const auto size = fs::file_size(pictures / "a.png");
  png("a.png", 200, 100);
  ASSERT_TRUE(bring({path(outside / "a.png")}));
  EXPECT_EQ(added(), (Names{"a-2.png", "a.png"}));
  EXPECT_EQ(fs::file_size(pictures / "a.png"), size);
  EXPECT_TRUE(level(L"a"));
  EXPECT_TRUE(level(L"a-2"));
  // and a drawing of the same name but for the capitals, with its palette
  fromProject("tz_rect.tpl");
  ASSERT_TRUE(bring({fromProject("tz_rect.tlv")}));
  fs::rename(outside / "tz_rect.tlv", outside / "TZ_RECT.tlv");
  ASSERT_TRUE(bring({path(outside / "TZ_RECT.tlv")}));
  EXPECT_TRUE(level(L"tz_rect"));
  EXPECT_TRUE(level(L"TZ_RECT-2"));
}

TEST_F(ShellImportTest, APixelIsOneOfTheCamera) {
  png("a.png", 1920, 1080, 72);
  ASSERT_TRUE(bring({path(outside / "a.png")}));
  const TPointD dpi    = level(L"a")->getDpi();
  const TPointD camera = scene()->getCurrentCamera()->getDpi();
  EXPECT_NEAR(dpi.x, camera.x, 1e-9);
  EXPECT_NEAR(dpi.y, camera.y, 1e-9);
  // and what a drawing of Toonz says of itself stays
  ASSERT_TRUE(bring({fromProject("card_tz.tlv")}));
  ASSERT_TRUE(level(L"card_tz"));
  EXPECT_NE(level(L"card_tz")->getProperties()->getDpiPolicy(),
            LevelProperties::DP_CustomDpi);
}

TEST_F(ShellImportTest, SeveralAreLayersAndOneStep) {
  app.getCurrentFrame()->setFrame(1);
  const TFilePath tlv = fromProject("tz_rect.tlv");
  fromProject("tz_rect.tpl");
  ASSERT_TRUE(bring({png("a.png"), png("b.png"), tlv}));
  EXPECT_EQ(cells(0, 3), "- a -");
  EXPECT_EQ(cells(1, 3), "- b -");
  EXPECT_EQ(cells(2, 2), "- tz_rect:1");
  EXPECT_EQ(app.getCurrentColumn()->getColumnIndex(), 2);
  EXPECT_EQ(added(), (Names{"a.png", "b.png", "tz_rect.tlv", "tz_rect.tpl"}));
  history()->undo();
  EXPECT_EQ(xsheet()->getColumnCount(), 1);
  EXPECT_TRUE(xsheet()->isColumnEmpty(0));
  EXPECT_FALSE(level(L"a") || level(L"b") || level(L"tz_rect"));
}

TEST_F(ShellImportTest, AVectorPictureBecomesADrawing) {
  const TFilePath svg = text(
      "logo.svg",
      "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" height=\"100\">"
      "<path d=\"M10 10 L90 10 L90 90 Z\" fill=\"#ff0000\"/></svg>");
  ASSERT_TRUE(bring({svg}));
  EXPECT_EQ(added(), Names{"logo.pli"});
  EXPECT_EQ(filesIn(outside), std::set<std::string>{"logo.svg"});
  ASSERT_TRUE(level(L"logo"));
  EXPECT_EQ(level(L"logo")->getType(), PLI_XSHLEVEL);
}

//-----------------------------------------------------------------------------

TEST_F(ShellImportTest, WhatCannotBeReadIsLeftOut) {
  const TFilePath bad   = text("bad.png", "this is no picture"),
                  worse = text("worse.pli", "neither is this");
  ASSERT_TRUE(bring({bad, worse, png("good.png")}));
  EXPECT_EQ(added(), Names{"good.png"});
  EXPECT_EQ(cells(0, 1), "good");
  ASSERT_EQ(problems.size(), 2u);
  EXPECT_EQ(problems[0].file, bad);
  EXPECT_EQ(problems[1].file, worse);
  EXPECT_FALSE(level(L"bad") || level(L"worse"));

  const int steps = history()->getHistoryCount();
  EXPECT_FALSE(bring({bad}));
  EXPECT_EQ(history()->getHistoryCount(), steps);
}

TEST_F(ShellImportTest, CancelledNothingIsLeft) {
  png("shot.0001.png"), png("shot.0002.png"), png("shot.0003.png");
  std::atomic<int> pieces{0};
  std::atomic<bool> isToGoOn{false};
  {
    ShellImport import(app, look({path(outside / "shot.0001.png")}));
    import.setCheck([&] {
      if (++pieces == 2)
        while (!isToGoOn) std::this_thread::yield();
      return 0;
    });
    ASSERT_TRUE(import.start());
    while (pieces < 2) std::this_thread::yield();
    EXPECT_FALSE(import.isCopied());
    EXPECT_GT(import.progress(), 0);
    EXPECT_LT(import.progress(), 1);
    EXPECT_FALSE(added().empty());
    isToGoOn = true;
    import.cancel();
    EXPECT_FALSE(import.finish());
  }
  EXPECT_TRUE(added().empty());
  EXPECT_FALSE(document.isModified());
  EXPECT_EQ(xsheet()->getColumnCount(), 0);
}

// The corners of what a camera saved, and where they are when it is upright
TEST_F(ShellImportTest, APhotoTakenWithATurnedCameraIsUpright) {
  const TPixel32 red(230, 0, 0), green(0, 200, 0), blue(0, 0, 230),
      white(255, 255, 255);
  const auto photo = [&](const std::string &name, int orientation,
                         bool isLittle) {
    TRaster32P ras(64, 32);
    for (int y = 0; y < 32; ++y)
      for (int x = 0; x < 64; ++x)
        ras->pixels(y)[x] =
            y >= 16 ? (x < 32 ? red : green) : (x < 32 ? blue : white);
    TImageWriterP(path(outside / "plain.jpg"))->save(TRasterImageP(ras));
    std::ifstream in(outside / "plain.jpg", std::ios::binary);
    std::string all((std::istreambuf_iterator<char>(in)),
                    std::istreambuf_iterator<char>());
    const char o     = char(orientation);
    std::string tiff = isLittle
                           ? std::string("II*\0\x08\0\0\0\x01\0", 10) +
                                 std::string("\x12\x01\x03\0\x01\0\0\0", 8) +
                                 o + std::string("\0\0\0", 3)
                           : std::string("MM\0*\0\0\0\x08\0\x01", 10) +
                                 std::string("\x01\x12\0\x03\0\0\0\x01\0", 9) +
                                 o + std::string("\0\0", 2);
    tiff             = std::string("Exif\0\0", 6) + tiff + std::string(4, '\0');
    const std::string mark =
        std::string("\xff\xe1\0", 3) + char(tiff.size() + 2) + tiff;
    return text(name, all.substr(0, 2) + mark + all.substr(2));
  };
  const auto corners = [&](const std::wstring &name) {
    TRasterImageP image =
        level(name)->getFrame(level(name)->getFirstFid(), false);
    TRaster32P ras  = image->getRaster();
    std::string all = std::to_string(ras->getLx()) + " ";
    for (int y : {ras->getLy() - 5, 4})
      for (int x : {4, ras->getLx() - 5}) {
        const TPixel32 p = ras->pixels(y)[x];
        all += p.r > 128 ? (p.g > 128 ? 'W' : 'R') : p.g > 128 ? 'G' : 'B';
      }
    return all;
  };
  const char *expected[] = {"64 RGBW", "64 GRWB", "64 WBGR", "64 BWRG",
                            "32 RBGW", "32 BRWG", "32 WGBR", "32 GWRB"};
  for (int o = 1; o <= 8; ++o) {
    const std::string name = "photo" + std::string(1, char('a' + o));
    ASSERT_TRUE(bring({photo(name + ".jpg", o, o % 2)}));
    EXPECT_EQ(corners(::to_wstring(name)), expected[o - 1]) << o;
    // what is upright is the file as it was
    EXPECT_TRUE(fs::exists(pictures / (name + (o == 1 ? ".jpg" : ".png"))));
    history()->undo();
  }
  // of several all are of one kind
  photo("trip.0001.jpg", 1, true);
  ASSERT_TRUE(bring({photo("trip.0002.jpg", 6, false)}));
  EXPECT_TRUE(fs::exists(pictures / "trip.0001.png"));
  EXPECT_TRUE(fs::exists(pictures / "trip.0002.png"));
  EXPECT_FALSE(fs::exists(pictures / "trip.0001.jpg"));
  EXPECT_EQ(level(L"trip")->getFrameCount(), 2);
}

TEST_F(ShellImportTest, AFullDiskKeepsWhatWasDone) {
  const TFilePath a = png("a.png");
  png("shot.0001.png"), png("shot.0002.png");
  int pieces = 0;
  ShellImport import(app,
                     look({a, path(outside / "shot.0001.png"), png("z.png")}));
  import.setCheck([&] { return ++pieces == 3 ? ENOSPC : 0; });
  ASSERT_TRUE(import.start());
  ASSERT_TRUE(import.finish());
  EXPECT_EQ(added(), Names{"a.png"});
  ASSERT_EQ(import.problems().size(), 2u);  // z was not tried
  EXPECT_EQ(import.problems()[0].reason, Problem::DiskFull);
  EXPECT_EQ(import.problems()[1].reason, Problem::DiskFull);
}

TEST_F(ShellImportTest, ACopyOfALockedFileCanBeDrawnOn) {
  const TFilePath a = png("a.png");
  fs::permissions(toFs(a), fs::perms::owner_read);
  ASSERT_TRUE(bring({a}));
  EXPECT_NE(
      fs::status(pictures / "a.png").permissions() & fs::perms::owner_write,
      fs::perms::none);
  EXPECT_FALSE(level(L"a")->isReadOnly());
}

}  // namespace
