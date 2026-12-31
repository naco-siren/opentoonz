// The copies of what is not saved (core/shell, ShellRecovery): made beside the
// scene, gone when it is saved or let go, and offered again after the program
// ended without either. Here "it ended" is a ShellRecovery that is destroyed
// with the scene still open; the real kill -9 is in tools/appdrive
// (cases_shell/recover*.txt).

#include "shell_test_env.h"

#include "shell/shellrecovery.h"

#include "toonz/levelproperties.h"
#include "toonz/levelset.h"
#include "toonz/toonzscene.h"
#include "toonz/tpalettehandlecore.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/txshcell.h"
#include "toonz/txsheet.h"
#include "toonz/txshsimplelevel.h"

#include "tconvert.h"
#include "tpalette.h"
#include "trasterimage.h"
#include "tstream.h"
#include "tstroke.h"
#include "tsystem.h"
#include "ttoonzimage.h"
#include "tvectorimage.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <thread>

namespace fs = std::filesystem;
using namespace shell_test;

namespace {

typedef DocumentHost::Recovery Answer;

class ShellRecoveryTest : public ShellTest {
public:
  fs::path base;
  std::unique_ptr<ShellRecovery> recovery;

  void SetUp() override {
    ShellTest::SetUp();
    base = fs::u8path(::to_string(scratch().getWideString())) / "recovery";
    fs::remove_all(base);
    start();
  }
  void TearDown() override {
    recovery.reset();
    asked.answer = DocumentHost::Answer::DontSave;
    document.newScene();
  }

  void start() {
    recovery.reset(new ShellRecovery(app, document,
                                     TFilePath(::to_wstring(base.u8string()))));
    recovery->setDelay(0);
  }
  //! The program ends without having asked, and starts again.
  void crash() {
    recovery.reset();
    asked.answer = DocumentHost::Answer::DontSave;
    ASSERT_TRUE(document.newScene());
    asked = DocumentHost();
    start();
  }
  //! All of a copy.
  void copy() {
    for (int i = 0; i < 1000; ++i) {
      if (recovery->work() >= 1 && i > 0) break;
      recovery->finish();
    }
    recovery->finish();
  }
  bool recover() {
    asked.recovery = Answer::Recover;
    return recovery->offer();
  }

  //! Of the files below \p folder, what is in them.
  static std::map<std::string, std::string> files(const fs::path &folder) {
    std::map<std::string, std::string> all;
    std::error_code e;
    for (const auto &f : fs::recursive_directory_iterator(folder, e))
      if (f.is_regular_file())
        all[fs::relative(f.path(), folder).u8string()] =
            std::string(std::istreambuf_iterator<char>(
                            std::ifstream(f.path(), std::ios::binary).rdbuf()),
                        {});
    return all;
  }
  static fs::path pathOf(const TFilePath &p) {
    return fs::u8path(::to_string(p.getWideString()));
  }
  //! The copies there are.
  int copies() const {
    int n = 0;
    std::error_code e;
    for (const auto &f : fs::directory_iterator(base, e)) n += f.is_directory();
    return n;
  }
  ToonzScene *scene() const { return app.getCurrentScene()->getScene(); }
  TXshSimpleLevel *level(const wchar_t *name) const {
    TXshLevel *l = scene()->getLevelSet()->getLevel(name);
    return l ? l->getSimpleLevel() : nullptr;
  }
  int strokes(int frame = 0) const {
    const TXshCell cell = xsheet()->getCell(frame, 0);
    TVectorImageP image = cell.isEmpty() ? TImageP() : cell.getImage(false);
    return image ? int(image->getStrokeCount()) : -1;
  }
  static bool same(const TRaster32P &a, const TRaster32P &b, int most = 0) {
    if (a->getSize() != b->getSize()) return false;
    for (int y = 0; y < a->getLy(); ++y)
      for (int x = 0; x < a->getLx(); ++x) {
        const TPixel32 &p = a->pixels(y)[x], &q = b->pixels(y)[x];
        if (std::abs(p.r - q.r) > most || std::abs(p.g - q.g) > most ||
            std::abs(p.b - q.b) > most)
          return false;
      }
    return true;
  }
  //! One scene of the user's own, with a line in it.
  TFilePath savedScene(const char *name) {
    const TFilePath folder = scratch() + TFilePath(name);
    TSystem::mkDir(folder);
    app.getCurrentTool()->setTool(T_Brush);
    drawLine();
    asked.saveTo = folder + TFilePath("line.tnz");
    EXPECT_TRUE(document.save());
    return asked.saveTo;
  }
};

}  // namespace

//-----------------------------------------------------------------------------

TEST_F(ShellRecoveryTest, NothingIsWrittenWithoutAChange) {
  copy();
  EXPECT_FALSE(fs::exists(base));
  const TFilePath path = savedScene("unchanged");
  ASSERT_TRUE(document.open(path));
  copy();
  EXPECT_EQ(copies(), 0);
  EXPECT_FALSE(recover());
  EXPECT_TRUE(asked.offered.empty());
}

TEST_F(ShellRecoveryTest, ASceneThatWasSaved) {
  const TFilePath path   = savedScene("saved_before");
  const fs::path folder  = pathOf(path.getParentDir());
  const fs::path project = pathOf(shell_test::project());
  drawLine();
  xsheet()->setCell(3, 0, xsheet()->getCell(0, 0));
  app.getCurrentXsheet()->notifyXsheetChanged();
  const auto before        = files(folder);
  const auto projectBefore = files(project);
  const TRaster32P picture = this->picture();
  copy();
  EXPECT_EQ(copies(), 1);
  crash();
  EXPECT_EQ(files(folder), before) << "the user's files are left alone";
  EXPECT_EQ(files(project), projectBefore);

  ASSERT_TRUE(recover());
  EXPECT_EQ(asked.offered, std::vector<std::wstring>{L"line"});
  EXPECT_NEAR(double(asked.offeredTime), double(std::time(nullptr)), 60);
  EXPECT_TRUE(asked.told.empty());
  EXPECT_EQ(document.name(), L"line");
  EXPECT_FALSE(scene()->isUntitled());
  EXPECT_EQ(scene()->decodeFilePath(scene()->getScenePath()), path);
  EXPECT_TRUE(document.isModified());
  EXPECT_EQ(strokes(), 2);
  EXPECT_FALSE(xsheet()->getCell(3, 0).isEmpty());
  EXPECT_TRUE(same(this->picture(), picture, 2));
  EXPECT_EQ(files(folder), before);

  // it saves where it was, and then the copy is not needed
  EXPECT_EQ(copies(), 1);
  ASSERT_TRUE(document.save());
  EXPECT_EQ(asked.askedWhere, 0);
  recovery->finish();
  EXPECT_EQ(copies(), 0);
  ASSERT_TRUE(document.open(path));
  EXPECT_EQ(strokes(), 2);
}

TEST_F(ShellRecoveryTest, ASceneThatNeverWas) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  const TRaster32P picture = this->picture();
  copy();
  crash();
  ASSERT_TRUE(recover());
  EXPECT_TRUE(asked.told.empty());
  EXPECT_TRUE(scene()->isUntitled());
  EXPECT_TRUE(document.isModified());
  EXPECT_EQ(strokes(), 1);
  EXPECT_TRUE(same(this->picture(), picture, 2));

  // it is asked where, as before
  const TFilePath folder = scratch() + TFilePath("at_last");
  TSystem::mkDir(folder);
  asked.saveTo = folder + TFilePath("drawn.tnz");
  ASSERT_TRUE(document.save());
  EXPECT_EQ(asked.askedWhere, 1);
  recovery->finish();
  EXPECT_EQ(copies(), 0);
  ASSERT_TRUE(document.open(asked.saveTo));
  EXPECT_EQ(strokes(), 1);
}

TEST_F(ShellRecoveryTest, OnlyADrawingChanged) {
  const TFilePath path = savedScene("only_a_drawing");
  drawLine();
  app.getCurrentScene()->setDirtyFlag(false);  // the sheet is as it was
  ASSERT_TRUE(document.isModified());
  copy();
  EXPECT_EQ(recovery->writtenDrawings(), 1);
  crash();
  ASSERT_TRUE(recover());
  EXPECT_EQ(scene()->decodeFilePath(scene()->getScenePath()), path);
  EXPECT_EQ(strokes(), 2);
  ASSERT_TRUE(document.save());
  ASSERT_TRUE(document.open(path));
  EXPECT_EQ(strokes(), 2);
}

TEST_F(ShellRecoveryTest, OnlyAColourChanged) {
  const TFilePath path = savedScene("only_a_colour");
  ASSERT_TRUE(document.open(path));
  TXshSimpleLevel *level = xsheet()->getCell(0, 0).getSimpleLevel();
  TPalette *palette      = level->getPalette();
  palette->getStyle(1)->setMainColor(TPixel32(10, 200, 30));
  palette->setDirtyFlag(true);
  app.getPaletteController()->getCurrentLevelPalette()->notifyPaletteChanged();
  copy();
  EXPECT_EQ(recovery->writtenDrawings(), 0);
  crash();
  ASSERT_TRUE(recover());
  level = xsheet()->getCell(0, 0).getSimpleLevel();
  EXPECT_EQ(level->getPalette()->getStyle(1)->getMainColor(),
            TPixel32(10, 200, 30));
  EXPECT_EQ(strokes(), 1);
  ASSERT_TRUE(document.save());
  ASSERT_TRUE(document.open(path));
  level = xsheet()->getCell(0, 0).getSimpleLevel();
  EXPECT_EQ(level->getPalette()->getStyle(1)->getMainColor(),
            TPixel32(10, 200, 30));
}

//-----------------------------------------------------------------------------

// Pixels come back as they were, of every kind
TEST_F(ShellRecoveryTest, PixelsOfEveryKind) {
  const auto fill = [](const TRasterP &ras) {
    for (int y = 0; y < ras->getLy(); ++y)
      for (int x = 0; x < ras->getLx() * ras->getPixelSize(); ++x)
        ras->getRawData(0, y)[x] = UCHAR((x * 7 + y * 13) % 120);
  };
  std::vector<TRasterP> rasters = {TRasterCM32P(37, 21), TRaster32P(37, 21),
                                   TRaster64P(37, 21), TRasterFP(37, 21),
                                   TRasterGR8P(37, 21)};
  std::vector<std::wstring> names;
  for (size_t i = 0; i < rasters.size(); ++i) {
    fill(rasters[i]);
    const int type = i == 0 ? TZP_XSHLEVEL : OVL_XSHLEVEL;
    TXshSimpleLevel *l =
        scene()
            ->createNewLevel(type, L"pixels" + std::to_wstring(i))
            ->getSimpleLevel();
    names.push_back(l->getName());
    TImageP image;
    if (i == 0) {
      TToonzImageP ti(TRasterCM32P(rasters[i]), TRect(3, 4, 30, 18));
      ti->setDpi(72, 90);
      image = ti;
    } else {
      TRasterImageP ri(rasters[i]);
      ri->setDpi(72, 90);
      ri->setSavebox(TRect(3, 4, 30, 18));
      image = ri;
    }
    l->setFrame(TFrameId(2, L"b"), image);
    l->getProperties()->setImageDpi(TPointD(72, 90));
    l->getProperties()->setImageRes(TDimension(37, 21));
    l->setDirtyFlag(true);
    xsheet()->setCell(0, int(i), TXshCell(l, TFrameId(2, L"b")));
  }
  app.getCurrentScene()->setDirtyFlag(true);
  app.getCurrentXsheet()->notifyXsheetChanged();
  copy();
  EXPECT_EQ(recovery->writtenDrawings(), int(rasters.size()));
  crash();
  ASSERT_TRUE(recover());
  for (size_t i = 0; i < rasters.size(); ++i) {
    SCOPED_TRACE(i);
    TXshSimpleLevel *l = level(names[i].c_str());
    ASSERT_TRUE(l);
    EXPECT_EQ(l->getFids(), std::vector<TFrameId>{TFrameId(2, L"b")});
    EXPECT_EQ(l->getProperties()->getImageDpi(), TPointD(72, 90));
    EXPECT_EQ(l->getProperties()->getImageRes(), TDimension(37, 21));
    const TImageP image = l->getFrame(TFrameId(2, L"b"), false);
    ASSERT_TRUE(image);
    const TRasterP ras = image->raster();
    ASSERT_TRUE(ras);
    ASSERT_EQ(ras->getSize(), rasters[i]->getSize());
    ASSERT_EQ(ras->getPixelSize(), rasters[i]->getPixelSize());
    for (int y = 0; y < ras->getLy(); ++y)
      ASSERT_EQ(std::memcmp(ras->getRawData(0, y), rasters[i]->getRawData(0, y),
                            ras->getLx() * ras->getPixelSize()),
                0);
    double dx = 0, dy = 0;
    if (TToonzImageP ti = image) {
      ti->getDpi(dx, dy);
      EXPECT_EQ(ti->getSavebox(), TRect(3, 4, 30, 18));
    } else if (TRasterImageP ri = image) {
      ri->getDpi(dx, dy);
      EXPECT_EQ(ri->getSavebox(), TRect(3, 4, 30, 18));
    }
    EXPECT_EQ(TPointD(dx, dy), TPointD(72, 90));
  }
}

// Drawings that have other numbers than in the level's file, or are gone
TEST_F(ShellRecoveryTest, DrawingsThatMovedOrWent) {
  TXshSimpleLevel *l =
      scene()->createNewLevel(PLI_XSHLEVEL, L"moved")->getSimpleLevel();
  const auto withStrokes = [](int n) {
    TVectorImageP v = new TVectorImage;
    for (int i = 0; i < n; ++i)
      v->addStroke(new TStroke(std::vector<TThickPoint>{
          {0, 10. * i, 2}, {50, 10. * i, 2}, {100, 10. * i, 2}}));
    return TImageP(v);
  };
  for (int f = 1; f <= 4; ++f) l->setFrame(TFrameId(f), withStrokes(f));
  l->setDirtyFlag(true);
  xsheet()->setCell(0, 0, TXshCell(l, TFrameId(1)));
  const TFilePath folder = scratch() + TFilePath("moved");
  TSystem::mkDir(folder);
  const TFilePath path = folder + TFilePath("moved.tnz");
  asked.saveTo         = path;
  ASSERT_TRUE(document.save());
  ASSERT_TRUE(document.open(path));

  l = level(L"moved");
  l->eraseFrame(TFrameId(2));
  std::vector<TFrameId> fids = {TFrameId(1), TFrameId(7), TFrameId(8)};
  l->renumber(fids);
  l->setFrame(TFrameId(3), withStrokes(9));
  l->setDirtyFlag(true);
  app.getCurrentScene()->setDirtyFlag(true);
  copy();
  crash();
  ASSERT_TRUE(recover());
  l                = level(L"moved");
  const auto count = [&](int f) {
    TVectorImageP v = l->getFrame(TFrameId(f), false);
    return v ? int(v->getStrokeCount()) : -1;
  };
  EXPECT_EQ(l->getFids(), (std::vector<TFrameId>{TFrameId(1), TFrameId(3),
                                                 TFrameId(7), TFrameId(8)}));
  EXPECT_EQ(count(1), 1);
  EXPECT_EQ(count(3), 9);
  EXPECT_EQ(count(7), 3);
  EXPECT_EQ(count(8), 4);
  ASSERT_TRUE(document.save());
  ASSERT_TRUE(document.open(path));
  l = level(L"moved");
  EXPECT_EQ(l->getFids().size(), 4u);
  EXPECT_EQ(count(8), 4);
}

//-----------------------------------------------------------------------------

TEST_F(ShellRecoveryTest, OnlyWhatChangedIsWrittenAgain) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  app.getCurrentFrame()->setFrame(1);
  drawLine();
  copy();
  const int drawings = recovery->writtenDrawings();
  EXPECT_EQ(drawings, 2);
  EXPECT_EQ(recovery->writtenLists(), 1);
  const auto before = files(base);

  // told of a change that is none
  app.getCurrentScene()->notifySceneChanged();
  copy();
  EXPECT_EQ(recovery->writtenLists(), 1);
  EXPECT_EQ(files(base), before);

  drawLine();
  copy();
  EXPECT_EQ(recovery->writtenDrawings(), drawings + 1);
  EXPECT_EQ(recovery->writtenLists(), 2);
  // and what is replaced goes
  EXPECT_EQ(files(base).size(), before.size());
}

TEST_F(ShellRecoveryTest, NotWhileTheToolIsAtWork) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  viewport.move(at(200, 300));
  press(200, 300);
  drag(300, 320);
  for (int i = 0; i < 10; ++i) EXPECT_LT(recovery->work(), 1);
  recovery->finish();
  EXPECT_EQ(copies(), 0);
  drag(350, 330);
  release(350, 330);
  copy();
  EXPECT_EQ(copies(), 1);
}

TEST_F(ShellRecoveryTest, TwoMinutesAfterTheFirstChange) {
  recovery->setDelay(-1);
  EXPECT_EQ(ShellRecovery::preferredDelay(), 120);
  Preferences::instance()->setValue(autosavePeriod, 5);
  EXPECT_EQ(ShellRecovery::preferredDelay(), 300);
  Preferences::instance()->setValue(autosavePeriod, 15);
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  for (int i = 0; i < 10; ++i) recovery->work();
  recovery->finish();
  EXPECT_EQ(copies(), 0);
}

TEST_F(ShellRecoveryTest, GoesWhenTheUserDoesNotWantToSave) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  copy();
  EXPECT_EQ(copies(), 1);
  asked.answer = DocumentHost::Answer::Cancel;
  EXPECT_FALSE(document.newScene());
  recovery->finish();
  EXPECT_EQ(copies(), 1);
  asked.answer = DocumentHost::Answer::DontSave;
  EXPECT_TRUE(document.newScene());
  recovery->finish();
  EXPECT_EQ(copies(), 0);

  // a save that fails keeps it
  drawLine();
  copy();
  asked.saveTo = scratch() + TFilePath("not_there") + TFilePath("x.tnz");
  EXPECT_FALSE(document.save());
  recovery->finish();
  EXPECT_EQ(copies(), 1);
}

// The disk is full, or the like: said once, and tried again
TEST_F(ShellRecoveryTest, WhatCannotBeWritten) {
  std::ofstream(base) << "a file where the folder should be";
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  for (int i = 0; i < 8; ++i) recovery->work(), recovery->finish();
  EXPECT_EQ(asked.told.size(), 1u);
  EXPECT_TRUE(document.isModified());
  EXPECT_EQ(recovery->writtenLists(), 0);
  fs::remove(base);
  copy();
  copy();
  EXPECT_EQ(asked.told.size(), 1u);
  EXPECT_EQ(recovery->writtenLists(), 1);
  crash();
  ASSERT_TRUE(recover());
  EXPECT_EQ(strokes(), 1);
}

TEST_F(ShellRecoveryTest, LaterOrNever) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  copy();
  crash();
  EXPECT_FALSE(recovery->offer());  // later
  EXPECT_EQ(asked.offered.size(), 1u);
  EXPECT_EQ(copies(), 1);
  crash();
  asked.recovery = Answer::Discard;
  EXPECT_FALSE(recovery->offer());
  EXPECT_EQ(asked.offered.size(), 1u);
  EXPECT_EQ(copies(), 0);
}

// Twice in a row, the second time before there was another copy
TEST_F(ShellRecoveryTest, AProgramThatEndsAgain) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  copy();
  crash();
  ASSERT_TRUE(recover());
  crash();
  EXPECT_EQ(copies(), 1);
  ASSERT_TRUE(recover());
  EXPECT_EQ(strokes(), 1);
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  copy();
  EXPECT_EQ(copies(), 1);
  crash();
  ASSERT_TRUE(recover());
  EXPECT_EQ(strokes(), 2);
}

TEST_F(ShellRecoveryTest, OfAProgramThatStillRuns) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  copy();
  // (another would listen to the same document: only what it finds counts)
  std::unique_ptr<ShellRecovery> first = std::move(recovery);
  start();
  EXPECT_FALSE(recovery->offer());
  EXPECT_TRUE(asked.offered.empty());
  EXPECT_EQ(copies(), 1);
  recovery.reset();
  recovery = std::move(first);
}

TEST_F(ShellRecoveryTest, WhatIsNotOursOrDamagedIsLeftAlone) {
  fs::create_directories(base / "somebody's");
  std::ofstream(base / "somebody's" / "file") << "x";
  std::ofstream(base / "note.txt") << "y";
  const auto others = files(base);

  // begun and never complete
  fs::create_directories(base / "1_0");
  std::ofstream(base / "1_0" / "lock") << "";
  std::ofstream(base / "1_0" / "d1.pli") << "half";
  // a list that points out of its folder, and one that is cut off
  fs::create_directories(base / "2_0");
  std::ofstream(base / "2_0" / "lock") << "";
  std::ofstream(base / "2_0" / "recovery.xml")
      << "<recovery> <version> 1 </version> <contents> \"../note.txt\" "
         "</contents> </recovery>";
  fs::create_directories(base / "3_0");
  std::ofstream(base / "3_0" / "lock") << "";
  std::ofstream(base / "3_0" / "recovery.xml") << "<recovery> <version> 1";
  EXPECT_FALSE(recover());
  EXPECT_TRUE(asked.offered.empty());
  EXPECT_FALSE(fs::exists(base / "1_0"));
  EXPECT_TRUE(fs::exists(base / "2_0"));
  EXPECT_TRUE(fs::exists(base / "3_0"));
  auto now = files(base);
  for (const auto &o : others) EXPECT_EQ(now[o.first], o.second);
}

TEST_F(ShellRecoveryTest, ACopyThatCannotBeReadStays) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  copy();
  recovery.reset();
  for (const auto &f : fs::recursive_directory_iterator(base))
    if (f.path().extension() == ".tnz")
      std::ofstream(f.path(), std::ios::trunc) << "not a scene";
  crash();
  EXPECT_FALSE(recover());
  EXPECT_EQ(asked.told.size(), 1u);
  EXPECT_EQ(copies(), 1);
  EXPECT_FALSE(document.isModified());
  EXPECT_TRUE(scene()->isUntitled());
}

// What the writing thread puts together is what a file would have
TEST_F(ShellRecoveryTest, AStreamInMemoryIsTheFile) {
  int scenes = 0;
  for (const auto &f :
       fs::directory_iterator(pathOf(shell_test::project()) / "scenes")) {
    if (f.path().extension() != ".tnz") continue;
    SCOPED_TRACE(f.path().filename().u8string());
    ASSERT_TRUE(document.open(TFilePath(::to_wstring(f.path().u8string()))));
    const TFilePath file = scratch() + TFilePath("stream.tnz");
    {
      TOStream os(file, false);
      scene()->write(os);
    }
    TOMemoryStream memory(file);
    scene()->write(memory);
    std::string text;
    std::thread([&] { text = memory.text(); }).join();
    std::ifstream in(pathOf(file), std::ios::binary);
    EXPECT_EQ(text, std::string(std::istreambuf_iterator<char>(in), {}));
    ++scenes;
  }
  EXPECT_GT(scenes, 30);
}

// While the user draws and the canvas is drawn: for the thread sanitizer, and
// what is there in the end is whole
TEST_F(ShellRecoveryTest, WhileTheUserDraws) {
  Preferences::instance()->setValue(DefLevelType, TZP_XSHLEVEL);
  app.getCurrentTool()->setTool(T_Brush);
  for (int f = 0; f < 6; ++f) {
    app.getCurrentFrame()->setFrame(f);
    viewport.enter();
    viewport.move(at(100, 100 + 10 * f));
    press(100, 100 + 10 * f);
    for (int i = 1; i <= 15; ++i) {
      drag(100 + 20 * i, 100 + 10 * f + 5 * i);
      viewport.shown();
      recovery->work();
    }
    release(400, 175 + 10 * f);
    for (int i = 0; i < 5; ++i) {
      viewport.shown();
      recovery->work();
    }
  }
  const TRaster32P picture = this->picture();
  copy();
  EXPECT_TRUE(asked.told.empty());
  crash();
  ASSERT_TRUE(recover());
  app.getCurrentFrame()->setFrame(5);
  EXPECT_TRUE(same(this->picture(), picture));
}
