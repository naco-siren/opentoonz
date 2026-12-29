// The canvas of a native shell (core/shell, ShellViewport): where the pointer
// is, how the scene is looked at, what is drawn again, and the keys.

#include "shell_test_env.h"

#include "timage_io.h"
#include "tpalette.h"
#include "tstroke.h"
#include "tvectorimage.h"
#include "toonz/palettecontrollercore.h"
#include "toonz/toonzscene.h"
#include "toonz/tpalettehandlecore.h"
#include "toonz/txshcell.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txsheet.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshsimplelevel.h"
#include "tundo.h"

#include <chrono>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>

using namespace shell_test;

namespace {

class ShellViewportTest : public ShellTest {
public:
  void expectNear(const TPointD &a, const TPointD &b) {
    EXPECT_NEAR(a.x, b.x, 1e-6);
    EXPECT_NEAR(a.y, b.y, 1e-6);
  }

  // what a viewport that has kept nothing would show
  TRaster32P drawnAnew() {
    ViewportHost host;
    ShellViewport fresh(app, host);
    fresh.resize(viewport.size(), viewport.getDevPixRatio());
    fresh.setViewMatrix(viewport.getViewMatrix());
    EXPECT_TRUE(fresh.draw());
    fresh.finish();
    TRaster32P picture = host.tiles.picture(fresh);
    if (TTool *tool = app.getCurrentTool()->getTool())
      tool->setViewer(&viewport);
    return picture;
  }
  static int differences(const TRaster32P &a, const TRaster32P &b) {
    int n = 0;
    for (int y = 0; y < a->getLy(); ++y)
      for (int x = 0; x < a->getLx(); ++x)
        n += a->pixels(y)[x] != b->pixels(y)[x];
    return n;
  }
};

}  // namespace

TEST_F(ShellViewportTest, ThePointerInTheScene) {
  viewport.setViewMatrix(TTranslation(10, -20) * TScale(2));
  // the middle of the view, 10 to the right of it is the scene's
  expectNear(viewport.winToWorld(TPointD(Lx / 2 + 10, Ly / 2 - 20)),
             TPointD(0, 0));
  const TPointD p(123, 45);
  expectNear(viewport.worldToPos(viewport.winToWorld(p)), p);
}

TEST_F(ShellViewportTest, TheWholeCameraIsSeenAtFirst) {
  const TRectD camera = viewport.getCameraRect();
  EXPECT_GT(camera.x0, -Lx / 2);
  EXPECT_LT(camera.x1, Lx / 2);
  EXPECT_NEAR(camera.getLx(), 0.95 * Lx, 1);  // 16:9 in 4:3
}

TEST_F(ShellViewportTest, ZoomingKeepsWhatIsUnderThePointer) {
  const TPointD at(100, 77);
  const TPointD before = viewport.winToWorld(at);
  viewport.zoom(at, 1.7);
  expectNear(viewport.winToWorld(at), before);
  viewport.rotate(before, 30);
  expectNear(viewport.winToWorld(at), before);
  viewport.pan(TPointD(5, 9));  // down, on the screen
  expectNear(viewport.winToWorld(at + TPointD(5, -9)), before);
}

TEST_F(ShellViewportTest, ZoomingHasItsLimits) {
  for (int i = 0; i < 100; ++i) viewport.zoom(TPointD(0, 0), 2);
  EXPECT_LT(viewport.getViewMatrix().det(), 1e6);
  for (int i = 0; i < 200; ++i) viewport.zoom(TPointD(0, 0), 0.5);
  EXPECT_GT(viewport.getViewMatrix().det(), 1e-6);
}

TEST_F(ShellViewportTest, AnotherScreenShowsTheSame) {
  const TPointD corner = viewport.winToWorld(TPointD(0, 0));
  viewport.resize(TDimension(2 * Lx, 2 * Ly), 2);
  expectNear(viewport.winToWorld(TPointD(0, 0)), corner);
  EXPECT_TRUE(viewport.draw());
  EXPECT_EQ(picture()->getLx(), 2 * Lx);
  EXPECT_EQ(differences(picture(), drawnAnew()), 0);
}

// Only the part the tool told of is drawn again: the same as everything, on
// each kind of level
TEST_F(ShellViewportTest, WhatIsKeptIsWhatWouldBeDrawnAnew) {
  for (int type : {PLI_XSHLEVEL, TZP_XSHLEVEL, OVL_XSHLEVEL}) {
    SCOPED_TRACE(type);
    asked.answer = DocumentHost::Answer::DontSave;
    Preferences::instance()->setValue(DefLevelType, type);
    ASSERT_TRUE(document.newScene());
    app.getCurrentTool()->setTool(T_Brush);
    viewport.enter();
    viewport.draw();
    press(200, 200);
    for (int i = 1; i <= 12; ++i) {
      drag(200 + 15 * i, 200 + (i % 3) * 20);
      ASSERT_TRUE(viewport.draw());
      EXPECT_EQ(differences(picture(), drawnAnew()), 0) << i;
    }
    release(380, 200);
    ASSERT_TRUE(viewport.draw());
    TRaster32P after = picture();
    EXPECT_EQ(differences(after, drawnAnew()), 0);
    ASSERT_TRUE(document.undo());
    ASSERT_TRUE(viewport.draw());
    EXPECT_GT(differences(picture(), after), 100);
    EXPECT_EQ(differences(picture(), drawnAnew()), 0);
  }
}

// A stroke that is drawn and a view that is moved leave the scene's tiles
// alone; what comes into view is all that is drawn
TEST_F(ShellViewportTest, WhatIsThereIsNotDrawnAgain) {
  viewport.setPause(600, 600);  // (however slow this is)
  app.getCurrentTool()->setTool(T_Brush);
  viewport.enter();
  press(200, 200);
  drag(210, 200);
  viewport.draw();
  viewport.finish(true);
  int made = window.tiles.made, changed = window.tiles.changed;
  for (int i = 1; i <= 12; ++i) {
    drag(210 + 15 * i, 200 + 5 * i);
    ASSERT_TRUE(viewport.draw());
  }
  EXPECT_EQ(window.tiles.made, made);
  EXPECT_EQ(window.tiles.changed, changed);
  release(380, 260);

  viewport.draw();
  viewport.finish(true);
  made = window.tiles.made;
  for (int i = 0; i < 8; ++i) {
    viewport.pan(TPointD(7, -3));
    ASSERT_TRUE(viewport.draw());
  }
  // (those around are drawn too, and are among them)
  EXPECT_LE(window.tiles.made, made + 11);  // a row and a column
  for (const ShellViewport::Shown &tile : viewport.shown())
    EXPECT_TRUE(tile.isMoved);
  EXPECT_LE(differences(picture(), drawnAnew()), 50);  // see viewertiles.h
}

TEST_F(ShellViewportTest, TheTrackpadMovesByWholePixels) {
  viewport.setViewMatrix(TAffine());
  for (int i = 1; i <= 40; ++i) {
    viewport.pan(TPointD(0.3, -0.7));
    const TAffine view = viewport.getViewMatrix();
    EXPECT_EQ(view.a13, tround(view.a13));
    EXPECT_NEAR(view.a13, 0.3 * i, 0.51);
    EXPECT_NEAR(view.a23, 0.7 * i, 0.51);
  }
}

TEST_F(ShellViewportTest, ItIsClearAgainAfterZooming) {
  // (over when it says so, however slow this is)
  viewport.setPause(600, 600);
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  viewport.draw();
  viewport.finish(true);
  for (ViewerPicture::Gesture gesture :
       {ViewerPicture::Gesture::Sharpen, ViewerPicture::Gesture::Together,
        ViewerPicture::Gesture::Hold}) {
    SCOPED_TRACE(int(gesture));
    viewport.setGesture(gesture);
    const int made = window.tiles.made;
    viewport.zoom(TPointD(100, 100), 1.3);
    ASSERT_TRUE(viewport.draw());
    EXPECT_GT(window.nextRedraw, 0);
    if (gesture != ViewerPicture::Gesture::Hold) {
      EXPECT_EQ(window.tiles.made, made);
      EXPECT_FALSE(viewport.shown()[0].isMoved);
    }
    viewport.settle();
    ASSERT_TRUE(viewport.draw());
    EXPECT_EQ(differences(picture(), drawnAnew()), 0);
    viewport.finish(true);
  }
  viewport.setGesture(ViewerPicture::Gesture::Sharpen);
}

// While a selection is dragged only the drawing it is in is compared.
TEST_F(ShellViewportTest, ADraggedSelectionIsWhereItIs) {
  for (int level : {PLI_XSHLEVEL, TZP_XSHLEVEL, OVL_XSHLEVEL}) {
    SCOPED_TRACE(level);
    Preferences::instance()->setValue(DefLevelType, level);
    asked.answer = DocumentHost::Answer::DontSave;
    ASSERT_TRUE(document.newScene());
    app.getCurrentTool()->setTool(T_Brush);
    drawLine();
    app.getCurrentTool()->setTool(T_Selection);
    viewport.enter();
    viewport.draw();
    viewport.finish();
    viewport.move(at(150, 150));
    press(150, 150);
    drag(300, 250);
    drag(450, 330);
    release(450, 330);
    viewport.draw();
    viewport.finish();
    const TRaster32P before = picture();
    viewport.move(at(300, 240));
    press(300, 240);
    for (int i = 1; i <= 8; ++i) {
      drag(300 + 12 * i, 240 + 9 * i);
      ASSERT_TRUE(viewport.draw());
      viewport.finish();
      EXPECT_GT(differences(picture(), before), 100) << i;
      EXPECT_EQ(differences(picture(), drawnAnew()), 0) << i;
    }
    release(396, 312);
    ASSERT_TRUE(viewport.draw());
    viewport.finish();
    EXPECT_EQ(differences(picture(), drawnAnew()), 0);
  }
  Preferences::instance()->setValue(DefLevelType, PLI_XSHLEVEL);
}

// What is far away is drawn small when there is nothing else to do, and seen
// there until the tiles have come.
TEST_F(ShellViewportTest, APanShowsAnOverviewFirst) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  const auto wait = [&] {
    // as the window does: for the tiles, and as long as the viewport says
    // (which may be done with what the threads have just been given)
    for (int i = 0, quiet = 0; i < 800; ++i) {
      window.nextRedraw = 0;
      const int ready = window.ready, made = window.tiles.made;
      viewport.draw();
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
      quiet = window.nextRedraw <= 0 && ready == window.ready &&
                      made == window.tiles.made
                  ? quiet + 1
                  : 0;
      if (quiet == 60) return;
    }
    ADD_FAILURE() << "it never ends";
  };
  wait();
  const int made = window.tiles.made;
  wait();
  EXPECT_EQ(window.tiles.made, made);  // once
  const auto small = [&] {
    int n = 0;
    for (const ShellViewport::Shown &tile : viewport.shown())
      n += !tile.isMoved;
    return n;
  };
  EXPECT_EQ(small(), 0);
  const TAffine view = viewport.getViewMatrix();
  viewport.setViewMatrix(TTranslation(viewport.size().lx, 0) * view);
  ASSERT_TRUE(viewport.draw());
  EXPECT_GT(small(), 0);
  viewport.finish();
  EXPECT_EQ(small(), 0);
  EXPECT_LE(differences(picture(), drawnAnew()), 50);  // see viewertiles.h
}

// The tool's handles are the new frame's when the picture is
TEST_F(ShellViewportTest, TheToolWaitsForThePicture) {
  app.getCurrentTool()->setTool(T_Brush);
  for (int frame = 0; frame < 2; ++frame) {
    drawLine();
    document.stepFrame(1);
  }
  document.stepFrame(-1);
  viewport.draw();
  const TRaster32P second = picture();
  document.stepFrame(-1);
  ASSERT_TRUE(viewport.draw());
  // the one or the other, whichever it is by now
  const TRaster32P shown = window.tiles.picture(viewport);
  const TRaster32P first = picture();
  EXPECT_TRUE(differences(shown, second) == 0 ||
              differences(shown, first) == 0);
}

// Undo, another frame, another scene and a window that is closed, all while
// the threads draw
TEST_F(ShellViewportTest, ThingsGoWhileTheyAreDrawn) {
  for (int time = 0; time < 12; ++time) {
    SCOPED_TRACE(time);
    asked.answer = DocumentHost::Answer::DontSave;
    Preferences::instance()->setValue(
        DefLevelType, time % 2 ? int(TZP_XSHLEVEL) : int(PLI_XSHLEVEL));
    if (time % 3 == 2)
      ASSERT_TRUE(document.open(project() + TFilePath("scenes") +
                                TFilePath("stage_showcase.tnz")));
    else
      ASSERT_TRUE(document.newScene());
    // the scene that is there now, though nothing has been drawn of it
    EXPECT_EQ(viewport.readPixels(TRect(0, 0, 9, 9))->getLx(), 10);
    app.getCurrentTool()->setTool(T_Brush);
    drawLine();
    viewport.zoom(TPointD(300, 200), 1.1);
    viewport.settle();
    ASSERT_TRUE(viewport.draw());
    document.undo();
    ASSERT_TRUE(viewport.draw());
    document.stepFrame(1);
    ASSERT_TRUE(viewport.draw());
    document.stepFrame(-1);
    if (time % 4 == 0) {
      ViewportHost host;
      ShellViewport other(app, host);
      other.resize(viewport.size(), 1);
      other.setViewMatrix(viewport.getViewMatrix());
      ASSERT_TRUE(other.draw());
      other.zoom(TPointD(10, 20), 0.9);
      other.settle();
      ASSERT_TRUE(other.draw());
    }
    if (TTool *tool = app.getCurrentTool()->getTool())
      tool->setViewer(&viewport);
    if (time % 2 == 0) {
      ASSERT_TRUE(viewport.draw());
      EXPECT_EQ(differences(picture(), drawnAnew()), 0);
    }
  }
}

TEST_F(ShellViewportTest, AColumnTooLargeToBeCopiedIsNamed) {
  Preferences::instance()->setValue(DefLevelType, OVL_XSHLEVEL);
  ASSERT_TRUE(document.newScene());
  app.getCurrentTool()->setTool(T_Brush);
  viewport.setMemoryLimits(std::size_t(288) << 20, 0);
  drawLine();
  viewport.zoom(TPointD(100, 100), 1.3);
  viewport.settle();
  ASSERT_TRUE(viewport.draw());
  EXPECT_EQ(window.slow, std::vector<int>{0});
  EXPECT_FALSE(viewport.isBusy());
  EXPECT_EQ(differences(picture(), drawnAnew()), 0);
  viewport.setMemoryLimits(std::size_t(288) << 20, std::size_t(256) << 20);
  viewport.zoom(TPointD(100, 100), 1.3);
  viewport.settle();
  ASSERT_TRUE(viewport.draw());
  EXPECT_TRUE(window.slow.empty());
}

// The tiles against the picture drawn in one go, the tool on top of it (as the
// shell did before): the scene's lines are cut at other places, and what the
// tools draw is blended in another order. NEXTTOONZ_TOOL_PICTURES: a folder
// for pictures of both.
TEST_F(ShellViewportTest, LooksAsDrawnInOneGo) {
  const char *folder = std::getenv("NEXTTOONZ_TOOL_PICTURES");
  viewport.resize(TDimension(2 * Lx, 2 * Ly), 2);
  viewport.settle();
  const struct {
    int level;
    const char *tool;
    bool isDragged;
  } cases[] = {
      {PLI_XSHLEVEL, T_Brush, false},     {PLI_XSHLEVEL, T_Brush, true},
      {TZP_XSHLEVEL, T_Brush, true},      {OVL_XSHLEVEL, T_Brush, true},
      {PLI_XSHLEVEL, T_Hand, false},      {PLI_XSHLEVEL, T_Selection, false},
      {PLI_XSHLEVEL, T_Selection, true},  {TZP_XSHLEVEL, T_Selection, false},
      {OVL_XSHLEVEL, T_Selection, false}, {OVL_XSHLEVEL, T_Selection, true}};
  for (const auto &c : cases) {
    const std::string name = std::string(c.tool) + "_" +
                             std::to_string(c.level) +
                             (c.isDragged ? "_dragged" : "");
    SCOPED_TRACE(name);
    Preferences::instance()->setValue(DefLevelType, c.level);
    asked.answer = DocumentHost::Answer::DontSave;
    ASSERT_TRUE(document.newScene());
    app.getCurrentTool()->setTool(T_Brush);
    drawLine();
    app.getCurrentTool()->setTool(c.tool);
    viewport.enter();
    if (std::string(c.tool) == T_Selection) {
      // a box around the line, and then perhaps another one
      press(150, 150);
      drag(300, 250), drag(450, 330);
      release(450, 330);
    }
    if (c.isDragged) {
      viewport.move(at(120, 350));
      press(120, 350);
      for (int i = 1; i <= 10; ++i) drag(120 + 12 * i, 350 - 13 * i);
    }
    ASSERT_TRUE(viewport.draw());
    const TRaster32P tiles = picture();

    ToonzScene *scene = app.getCurrentScene()->getScene();
    ViewerPicture::Options options;
    options.view            = viewport.getViewMatrix();
    options.column          = app.getCurrentColumn()->getColumnIndex();
    options.table           = true;
    options.colorCard       = true;
    options.camera          = true;
    options.background      = viewport.background();
    options.tableColor      = Preferences::instance()->getTableColor();
    TTool *tool             = app.getCurrentTool()->getTool();
    const auto drawnInOneGo = [&](bool isWithTool) {
      ViewerPicture::Kept kept;
      EXPECT_TRUE(kept.draw(viewport.size(), scene, 0, options,
                            ViewerPicture::Changes(), [&](TCanvas &canvas) {
                              if (!isWithTool || !tool->isEnabled()) return;
                              TToolPainter::View view;
                              view.devPixRatio = 2;
                              TToolPainter painter(canvas, view);
                              painter.concat(options.view);
                              TAffine aff = tool->getMatrix();
                              if (tool->getToolType() & TTool::LevelTool)
                                aff *= TScale(viewport.getDpiScale().x,
                                              viewport.getDpiScale().y);
                              painter.concat(aff);
                              tool->draw(painter);
                            }));
      return kept.picture()->clone();
    };
    const TRaster32P whole = drawnInOneGo(true), bare = drawnInOneGo(false);
    TRaster32P scenes(viewport.size());  // the scene's tiles alone
    for (const ShellViewport::Shown &shown : viewport.shown())
      if (!shown.onWhite) window.tiles.put(scenes, shown);
    int drawn = 0, others = 0, far = 0, most = 0, inScene = 0;
    for (int y = 0; y < whole->getLy(); ++y)
      for (int x = 0; x < whole->getLx(); ++x) {
        const TPixel32 &p = whole->pixels(y)[x], &q = tiles->pixels(y)[x];
        const bool isScenes = bare->pixels(y)[x] != scenes->pixels(y)[x];
        inScene += isScenes;
        drawn += p != bare->pixels(y)[x];
        if (p == q || isScenes) continue;
        ++others;
        const int by = std::max(
            {std::abs(p.r - q.r), std::abs(p.g - q.g), std::abs(p.b - q.b)});
        most = std::max(most, by);
        far += by > 2;
      }
    // the scene: lines' edges; the tool: rounded once more, and where a
    // slanted line of dashes has one more pixel or less
    EXPECT_LE(inScene, whole->getLx() * whole->getLy() / 200);
    EXPECT_LE(far, drawn / 100);
    if (folder) {
      std::printf(
          "%s: the tool draws %d pixels, %d of them others, by up to %d; the "
          "scene's %d others\n",
          name.c_str(), drawn, others, most, inScene);
      const TFilePath to = TFilePath(folder);
      TImageWriter::save(to + TFilePath(name + "_one.png"), whole);
      TImageWriter::save(to + TFilePath(name + "_tiles.png"), tiles);
    }
    if (c.isDragged) release(240, 220);
  }
}

TEST_F(ShellViewportTest, EveryChangeAsksForARedraw) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  viewport.draw();
  for (int what = 0; what < 6; ++what) {
    window.redraws = 0;
    switch (what) {
    case 0:
      document.undo();
      break;
    case 1:
      document.stepFrame(1);
      break;
    case 2:
      document.stepColumn(1);
      break;
    case 3:
      viewport.pan(TPointD(3, 3));
      break;
    case 4:
      app.getCurrentTool()->setTool(T_Selection);
      break;
    case 5:
      app.getCurrentScene()->notifySceneChanged();
      break;
    }
    EXPECT_GT(window.redraws, 0) << what;
  }
}

TEST_F(ShellViewportTest, TheMiddleButtonPans) {
  app.getCurrentTool()->setTool(T_Brush);
  const TPointD at = viewport.winToWorld(TPointD(100, 100));
  press(50, 60, TMouseEvent::MiddleButton);
  drag(70, 50, TMouseEvent::MiddleButton);
  release(70, 50, TMouseEvent::MiddleButton);
  expectNear(viewport.winToWorld(TPointD(120, 110)), at);
  EXPECT_FALSE(document.isModified());
}

// A window can lose an event: the tool gets every stroke's end all the same
TEST_F(ShellViewportTest, AStrokeAlwaysEnds) {
  app.getCurrentTool()->setTool(T_Brush);
  viewport.enter();
  press(200, 200);
  drag(250, 220);
  viewport.move(at(260, 230));  // no button is down any more
  EXPECT_FALSE(app.getCurrentTool()->isToolBusy());
  EXPECT_EQ(TUndoManager::manager()->getHistoryCount(), 1);

  press(200, 250);
  drag(250, 270);
  press(250, 270, TMouseEvent::RightButton);  // the left one still down
  EXPECT_FALSE(app.getCurrentTool()->isToolBusy());
  release(250, 270, TMouseEvent::RightButton);
  EXPECT_EQ(TUndoManager::manager()->getHistoryCount(), 2);

  viewport.release(at(1, 1, TMouseEvent::LeftButton));  // of no press
  EXPECT_EQ(TUndoManager::manager()->getHistoryCount(), 2);
}

TEST_F(ShellViewportTest, AToolThatCannotWorkSaysWhy) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  xsheet()->getColumn(0)->lock(true);
  app.getCurrentXsheet()->notifyXsheetChanged();
  viewport.invalidateToolStatus();
  EXPECT_EQ(window.cursor, int(ToolCursor::ForbiddenCursor));
  press(100, 100);
  release(100, 100);
  ASSERT_EQ(window.disabled.size(), 1u);
  EXPECT_FALSE(window.disabled[0].empty());
}

TEST_F(ShellViewportTest, TheSpaceBarIsTheHand) {
  app.getCurrentTool()->setTool(T_Brush);
  const TKeyEvent space = [] {
    TKeyEvent e;
    e.m_key  = ' ';
    e.m_text = L" ";
    return e;
  }();
  EXPECT_TRUE(viewport.keyDown(space));
  EXPECT_EQ(app.getCurrentTool()->getTool()->getName(), T_Hand);
  EXPECT_TRUE(viewport.keyDown(space, true));
  viewport.keyUp(space);
  EXPECT_EQ(app.getCurrentTool()->getTool()->getName(), T_Brush);
}

// They step the frame and the column: the window's to do
TEST_F(ShellViewportTest, TheKeysNobodyWantsAreGivenBack) {
  for (const char *name : {T_Brush, T_Hand, T_Zoom, T_Selection}) {
    app.getCurrentTool()->setTool(name);
    for (int key : {int(TKeyEvent::Key_Left), int(TKeyEvent::Key_Right),
                    int(TKeyEvent::Key_Up), int(TKeyEvent::Key_Down)}) {
      TKeyEvent e;
      e.m_key = key;
      EXPECT_FALSE(viewport.wantsKey(e)) << name << " " << key;
      EXPECT_FALSE(viewport.keyDown(e)) << name << " " << key;
    }
  }
}

// A colour is dragged: every drawing that has it follows at once, and no
// other is looked at before that is over
TEST_F(ShellViewportTest, AColourThatIsDragged) {
  ToonzScene *scene = app.getCurrentScene()->getScene();
  TXsheet *xsh      = xsheet();
  const auto bar    = [](double y, int style) {
    TStroke *stroke = new TStroke(std::vector<TThickPoint>{
        TThickPoint(-150, y, 9), TThickPoint(0, y, 9), TThickPoint(150, y, 9)});
    stroke->setStyle(style);
    return stroke;
  };
  const auto level = [&](const std::wstring &name, double y,
                         TPalette *palette) {
    TXshSimpleLevel *sl =
        scene->createNewLevel(PLI_XSHLEVEL, name, TDimension(), 0)
            ->getSimpleLevel();
    if (palette) sl->setPalette(palette);
    const TVectorImageP image = new TVectorImage;
    image->setPalette(sl->getPalette());
    image->addStroke(bar(y, 1));
    sl->setFrame(TFrameId(1), image.getPointer());
    return sl;
  };
  // its own, one more with the same, one with another; and in a sub-xsheet
  TXshSimpleLevel *a = level(L"a", -150, nullptr);
  TPalette *palette  = a->getPalette();
  TXshSimpleLevel *b = level(L"b", -100, palette),
                  *c = level(L"c", -50, nullptr), *d = level(L"d", 0, palette);
  TXshChildLevel *child =
      scene->createNewLevel(CHILD_XSHLEVEL)->getChildLevel();
  child->getXsheet()->setCell(0, 0, TXshCell(d, TFrameId(1)));
  child->getXsheet()->updateFrameCount();
  for (int row = 0; row < 3; ++row) {
    int column = 0;
    for (TXshSimpleLevel *sl : {a, b, c})
      xsh->setCell(row, column++, TXshCell(sl, TFrameId(1)));
    xsh->setCell(row, column, TXshCell(child, TFrameId(1)));
  }
  xsh->updateFrameCount();
  // animated: another colour in the last frame
  palette->setKeyframe(1, 0);
  palette->setFrame(2);
  palette->getStyle(1)->setMainColor(TPixel32(20, 220, 20));
  palette->setKeyframe(1, 2);
  palette->setFrame(0);

  app.getCurrentColumn()->setColumnIndex(0);
  app.getCurrentXsheet()->notifyXsheetChanged();
  TPaletteHandleCore *handle =
      app.getPaletteController()->getCurrentLevelPalette();
  handle->setPalette(palette, 1);
  const auto settle = [&] {
    for (int i = 0; i < 2; ++i) {
      viewport.draw();
      viewport.finish();
      std::this_thread::sleep_for(std::chrono::milliseconds(300));
    }
  };
  settle();
  for (int row = 0; row < 3; ++row) {
    app.getCurrentFrame()->setFrame(row);
    settle();
    ASSERT_EQ(differences(picture(), drawnAnew()), 0) << row;
    TRaster32P before = picture();
    for (int i = 1; i <= 4; ++i) {
      const int key = row == 2 ? 2 : 0;  // the one before it
      palette->setFrame(key);
      TColorStyle *style = palette->getStyle(1)->clone();
      style->setMainColor(TPixel32(60 * i, 40 * row, 255 - 50 * i));
      palette->setStyle(1, style);
      palette->setKeyframe(1, key);
      palette->setFrame(0);
      handle->notifyColorStyleChanged(true);
      ASSERT_TRUE(viewport.draw());
      const TRaster32P now = picture();
      EXPECT_GT(differences(now, before), 1000) << row << ", " << i;
      EXPECT_EQ(differences(now, drawnAnew()), 0) << row << ", " << i;
      before = now;
    }
    // what nothing was said of waits until it is over
    TVectorImageP(c->getFrame(TFrameId(1), true))->addStroke(bar(60 + row, 1));
    handle->notifyColorStyleChanged(true);
    ASSERT_TRUE(viewport.draw());
    EXPECT_EQ(differences(picture(), before), 0);
    if (row == 1)
      handle->notifyColorStyleChanged(false);
    else
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    ASSERT_TRUE(viewport.draw());
    EXPECT_GT(differences(picture(), before), 100);
    EXPECT_EQ(differences(picture(), drawnAnew()), 0);
  }
}
