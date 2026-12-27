// The canvas of a native shell (core/shell, ShellViewport): where the pointer
// is, how the scene is looked at, what is drawn again, and the keys.

#include "shell_test_env.h"

#include "tundo.h"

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
    TRaster32P before = viewport.picture()->clone();
    ViewportHost host;
    ShellViewport fresh(app, host);
    fresh.resize(viewport.size(), viewport.getDevPixRatio());
    fresh.setViewMatrix(viewport.getViewMatrix());
    EXPECT_TRUE(fresh.draw());
    TRaster32P picture = fresh.picture()->clone();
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
  EXPECT_EQ(viewport.picture()->getLx(), 2 * Lx);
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
      EXPECT_EQ(differences(viewport.picture(), drawnAnew()), 0) << i;
    }
    release(380, 200);
    ASSERT_TRUE(viewport.draw());
    TRaster32P after = viewport.picture()->clone();
    EXPECT_EQ(differences(after, drawnAnew()), 0);
    ASSERT_TRUE(document.undo());
    ASSERT_TRUE(viewport.draw());
    EXPECT_GT(differences(viewport.picture(), after), 100);
    EXPECT_EQ(differences(viewport.picture(), drawnAnew()), 0);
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
