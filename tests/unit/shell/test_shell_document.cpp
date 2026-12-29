// The scene a native shell has open (core/shell, ShellDocument): new, open,
// draw, undo, save, and what the user is asked.

#include "shell_test_env.h"

#include "toonz/toonzscene.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/txshcell.h"
#include "toonz/txsheet.h"
#include "toonz/txshsimplelevel.h"

#include "tsystem.h"
#include "tstroke.h"
#include "tvectorimage.h"

#include <cmath>

using namespace shell_test;

namespace {

class ShellDocumentTest : public ShellTest {
public:
  int strokes(int frame = 0) const {
    const TXshCell cell = xsheet()->getCell(frame, 0);
    TVectorImageP image = cell.isEmpty() ? TImageP() : cell.getImage(false);
    return image ? int(image->getStrokeCount()) : -1;
  }
  TFilePath folder(const char *name) const {
    const TFilePath path = scratch() + TFilePath(name);
    TSystem::mkDir(path);
    return path;
  }
};

}  // namespace

TEST_F(ShellDocumentTest, ANewSceneHasNothingToSave) {
  EXPECT_FALSE(document.isModified());
  EXPECT_TRUE(document.mayLeave());
  EXPECT_EQ(asked.asked, 0);
  EXPECT_FALSE(document.undo());
}

// Not where the program was started, which may be a folder of others or /
TEST_F(ShellDocumentTest, ANewSceneHasItsFolderAmongTheSettings) {
  ASSERT_TRUE(document.newScene());
  const TFilePath path = app.getCurrentScene()->getScene()->getScenePath();
  EXPECT_TRUE((shell_test::scratch() + "stuff").isAncestorOf(path));
}

TEST_F(ShellDocumentTest, AStrokeOnAnEmptyCellMakesALevel) {
  ASSERT_TRUE(xsheet()->getCell(0, 0).isEmpty());
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  EXPECT_EQ(strokes(), 1);
  EXPECT_TRUE(document.isModified());

  // the next frame: another drawing of the same level
  document.stepFrame(1);
  EXPECT_EQ(app.getCurrentFrame()->getFrame(), 1);
  drawLine();
  EXPECT_EQ(strokes(1), 1);
  EXPECT_EQ(xsheet()->getCell(0, 0).getSimpleLevel(),
            xsheet()->getCell(1, 0).getSimpleLevel());
}

TEST_F(ShellDocumentTest, UndoAndRedo) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  drawLine();
  ASSERT_EQ(strokes(), 2);
  EXPECT_TRUE(document.undo());
  EXPECT_EQ(strokes(), 1);
  EXPECT_TRUE(document.redo());
  EXPECT_EQ(strokes(), 2);
  while (document.undo());
  EXPECT_LE(strokes(), 0);  // the cell is empty again
}

TEST_F(ShellDocumentTest, NoUndoWhileTheToolIsAtWork) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  press(100, 100);
  drag(150, 150);
  EXPECT_FALSE(document.undo());
  EXPECT_FALSE(document.redo());
  release(150, 150);
  EXPECT_EQ(strokes(), 2);
  EXPECT_TRUE(document.undo());
}

TEST_F(ShellDocumentTest, WhatIsSavedOpensAgain) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  asked.saveTo = folder("saved") + TFilePath("line");  // no extension
  ASSERT_TRUE(document.save());
  EXPECT_EQ(asked.askedWhere, 1);
  EXPECT_FALSE(document.isModified());
  EXPECT_EQ(document.name(), L"line");
  EXPECT_TRUE(asked.told.empty());

  // again: there is no need to ask where
  drawLine();
  EXPECT_TRUE(document.isModified());
  ASSERT_TRUE(document.save());
  EXPECT_EQ(asked.askedWhere, 1);

  ASSERT_TRUE(document.newScene());
  EXPECT_TRUE(xsheet()->getCell(0, 0).isEmpty());
  ASSERT_TRUE(document.open(asked.saveTo));
  EXPECT_TRUE(asked.told.empty());
  EXPECT_EQ(strokes(), 2);
  EXPECT_FALSE(document.isModified());
  EXPECT_FALSE(document.undo());
  EXPECT_EQ(asked.asked, 0);
}

TEST_F(ShellDocumentTest, LeavingAsksAndACancelKeepsTheScene) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  ToonzScene *scene = app.getCurrentScene()->getScene();
  EXPECT_FALSE(document.newScene());
  EXPECT_FALSE(document.open(project() + TFilePath("scenes/vector_basic.tnz")));
  EXPECT_EQ(asked.asked, 2);
  EXPECT_EQ(app.getCurrentScene()->getScene(), scene);
  EXPECT_EQ(strokes(), 1);
  EXPECT_TRUE(document.isModified());

  // to be saved, but nowhere: the same
  asked.answer = DocumentHost::Answer::Save;
  EXPECT_FALSE(document.newScene());
  EXPECT_EQ(asked.askedWhere, 1);
  EXPECT_EQ(strokes(), 1);

  asked.answer = DocumentHost::Answer::DontSave;
  EXPECT_TRUE(document.newScene());
  EXPECT_FALSE(document.isModified());
}

TEST_F(ShellDocumentTest, ASaveThatFailsSaysSoAndTheSceneStaysModified) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  asked.saveTo = scratch() + TFilePath("not there/line.tnz");
  EXPECT_FALSE(document.save());
  EXPECT_EQ(asked.told.size(), 1u);
  EXPECT_TRUE(document.isModified());
  asked.answer = DocumentHost::Answer::Save;
  EXPECT_FALSE(document.mayLeave());
}

TEST_F(ShellDocumentTest, WhatCannotBeOpenedLeavesTheSceneAlone) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  EXPECT_FALSE(document.open(project() + TFilePath("scenes/none.tnz")));
  EXPECT_FALSE(document.open(project() + TFilePath("scenes/scenes.xml")));
  EXPECT_EQ(asked.told.size(), 2u);
  EXPECT_EQ(asked.asked, 0);
  EXPECT_EQ(strokes(), 1);
}

TEST_F(ShellDocumentTest, AnInterruptedSaveIsAskedAbout) {
  const TFilePath path = project() + TFilePath("scenes/vector_basic.tnz");
  const TFilePath temp(path.getWideString() + L".tmp");
  TSystem::touchFile(temp);
  EXPECT_FALSE(document.open(path));
  EXPECT_TRUE(TFileStatus(temp).doesExist());
  asked.isToGoOn = true;
  EXPECT_TRUE(document.open(path));
  EXPECT_FALSE(TFileStatus(temp).doesExist());
  EXPECT_EQ(asked.askedToGoOn, 2);
  EXPECT_GT(strokes(), 0);
}

TEST_F(ShellDocumentTest, ASceneWithLevelsInItsOwnFolderStaysThere) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  ASSERT_TRUE(document.saveAs(folder("own") + TFilePath("a.tnz")));
  TXshSimpleLevel *level = xsheet()->getCell(0, 0).getSimpleLevel();
  level->setPath(TFilePath("$scenefolder/line.pli"), true);
  EXPECT_FALSE(document.saveAs(folder("other") + TFilePath("a.tnz")));
  EXPECT_EQ(asked.told.size(), 1u);
  EXPECT_TRUE(document.saveAs(folder("own") + TFilePath("b.tnz")));
  EXPECT_EQ(document.name(), L"b");
}

// Opening one scene after another: every kind of level, column and object
TEST_F(ShellDocumentTest, TheReferenceProjectOpensAndDraws) {
  for (const char *name :
       {"raster_png_basic", "toonz_raster_basic", "vector_basic",
        "vector_styles", "pegbar_hierarchy", "plastic_basic", "subxsheet",
        "sound_column", "stage_showcase", "fx_gallery_cpu"}) {
    SCOPED_TRACE(name);
    ASSERT_TRUE(document.open(project() + TFilePath("scenes") +
                              TFilePath(std::string(name) + ".tnz")));
    EXPECT_TRUE(asked.told.empty());
    EXPECT_FALSE(document.isModified());
    EXPECT_TRUE(viewport.draw());
    document.stepFrame(1);
    document.stepColumn(1);
    EXPECT_TRUE(viewport.draw());
  }
}

// A drawing just read has no regions until it is shown as the current one:
// the tools' work, and what is saved of it, goes by them
TEST_F(ShellDocumentTest, TheCurrentDrawingHasItsRegions) {
  ASSERT_TRUE(document.open(project() + TFilePath("scenes/vector_basic.tnz")));
  TXshSimpleLevel *level =
      app.getCurrentXsheet()->getXsheet()->getCell(0, 0).getSimpleLevel();
  ASSERT_TRUE(level);
  ASSERT_TRUE(viewport.draw());
  const TVectorImageP shown = level->getFrame(TFrameId(1), false);
  const TVectorImageP other = level->getFrame(TFrameId(2), false);
  ASSERT_TRUE(shown && other);
  // (its strokes are rounded on the way)
  const auto isRounded = [](const TVectorImageP &image) {
    for (UINT i = 0; i < image->getStrokeCount(); ++i)
      for (int j = 0; j < image->getStroke(i)->getControlPointCount(); ++j) {
        const TPointD p =
            128.0 * TPointD(image->getStroke(i)->getControlPoint(j));
        if (p.x != std::floor(p.x) || p.y != std::floor(p.y)) return false;
      }
    return true;
  };
  EXPECT_TRUE(isRounded(shown));
  EXPECT_FALSE(isRounded(other));
}
