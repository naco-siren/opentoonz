// The palette of the current level as the shells' panels get it (core/shell,
// ShellPalette): what is chosen, added, renamed and coloured, and the undo of
// each.

#include "shell_test_env.h"

#include "shell/shellpalette.h"

#include "toonz/tpalettehandlecore.h"
#include "toonz/txshsimplelevel.h"

#include "tcolorstyles.h"
#include "tpalette.h"
#include "tsimplecolorstyles.h"
#include "toonz/imagestyles.h"
#include "tstroke.h"
#include "tundo.h"
#include "tvectorimage.h"

#include <algorithm>
#include <memory>
#include <random>

using namespace shell_test;

namespace {

typedef ShellPalette::Change Change;

class ShellPaletteTest : public ShellTest {
public:
  std::vector<Change> changes;
  std::unique_ptr<ShellPalette> panel;

  void SetUp() override {
    ShellTest::SetUp();
    panel.reset(
        new ShellPalette(app, [this](Change c) { changes.push_back(c); }));
  }
  void TearDown() override {
    panel.reset();
    ShellTest::TearDown();
  }

  TPaletteHandleCore *handle() const {
    return app.getPaletteController()->getCurrentLevelPalette();
  }
  TPalette *palette() const { return handle()->getPalette(); }
  int undos() const { return TUndoManager::manager()->getHistoryCount(); }

  void drawSomething(int level = PLI_XSHLEVEL) {
    Preferences::instance()->setValue(DefLevelType, level);
    app.getCurrentTool()->setTool(T_Brush);
    drawLine();
    ASSERT_NE(palette(), nullptr);
    changes.clear();
  }
  int strokesOf(int style) const {
    TVectorImageP image =
        app.getCurrentLevel()->getSimpleLevel()->getFrame(TFrameId(1), false);
    int n = 0;
    for (int i = 0; i < (int)image->getStrokeCount(); ++i)
      n += image->getStroke(i)->getStyle() == style;
    return n;
  }
  TRaster32P drawn() {
    viewport.draw();
    return picture();
  }
  bool wasTold(Change change) const {
    return std::count(changes.begin(), changes.end(), change) > 0;
  }
};

}  // namespace

//-----------------------------------------------------------------------------

TEST_F(ShellPaletteTest, WithoutALevelNothingCanBeDone) {
  EXPECT_TRUE(panel->isEmpty());
  EXPECT_TRUE(panel->pages().empty());
  EXPECT_TRUE(panel->styles().empty());
  EXPECT_EQ(panel->current(), -1);
  EXPECT_FALSE(panel->hasColor());
  EXPECT_FALSE(panel->isLocked());
  EXPECT_FALSE(panel->select(1));
  EXPECT_FALSE(panel->showPage(0));
  EXPECT_FALSE(panel->addStyle());
  EXPECT_FALSE(panel->addPage());
  EXPECT_FALSE(panel->renameStyle(1, L"a"));
  EXPECT_FALSE(panel->renamePage(0, L"a"));
  EXPECT_FALSE(panel->setColor(TPixel32::Red));
  EXPECT_FALSE(panel->setChannel(ShellPalette::Hue, 7, true));
  EXPECT_FALSE(panel->icon(1, TDimension(10, 10)));
}

TEST_F(ShellPaletteTest, ShowsThePaletteOfTheLevel) {
  drawSomething();
  EXPECT_FALSE(panel->isEmpty());
  ASSERT_EQ(panel->pages().size(), 1u);
  ASSERT_EQ(panel->styles().size(), 2u);
  EXPECT_EQ(panel->styles()[0].id, 0);
  EXPECT_EQ(panel->styles()[1].id, 1);
  EXPECT_EQ(panel->styles()[1].name, L"color_1");
  EXPECT_EQ(panel->styles()[1].color, TPixel32::Black);
  EXPECT_TRUE(panel->styles()[1].isPlain);
  EXPECT_EQ(panel->current(), 1);
  EXPECT_TRUE(panel->hasColor());

  // the transparent one can be drawn with, and stays as it is
  EXPECT_TRUE(panel->select(0));
  EXPECT_FALSE(panel->hasColor());
  EXPECT_FALSE(panel->setColor(TPixel32::Red));

  // another scene, another palette
  changes.clear();
  asked.answer = DocumentHost::Answer::DontSave;
  ASSERT_TRUE(document.newScene());
  EXPECT_TRUE(panel->isEmpty());
  EXPECT_TRUE(wasTold(Change::Styles));
}

// It is said to have changed at every other layer: the shell is not to make its
// list anew for that.
TEST_F(ShellPaletteTest, IsNotAnotherOneBecauseItIsSaidToHaveChanged) {
  drawSomething();
  TPaletteHandleCore *handle =
      app.getPaletteController()->getCurrentLevelPalette();
  changes.clear();
  handle->notifyPaletteChanged();
  EXPECT_TRUE(wasTold(Change::Values));
  EXPECT_FALSE(wasTold(Change::Styles));

  // one that has as many styles, of the same numbers
  TPaletteP was = handle->getPalette(), other = was->clone();
  changes.clear();
  handle->setPalette(other.getPointer());
  EXPECT_TRUE(wasTold(Change::Styles));
  handle->setPalette(was.getPointer());
}

// The first column is what is current when a scene has been opened, whatever it
// holds, as in the Qt application: in this one it is an effect, a color card.
TEST_F(ShellPaletteTest, IsThatOfTheFirstColumnOfTheSceneOpened) {
  app.getCurrentTool()->setTool(T_Brush);
  for (int i = 0; i < 2; ++i) {
    ASSERT_TRUE(document.open(project() + "scenes/vector_basic.tnz"));
    EXPECT_FALSE(panel->isEmpty());
    EXPECT_FALSE(panel->styles().empty());

    ASSERT_TRUE(document.open(project() + "scenes/vector_styles.tnz"));
    EXPECT_EQ(app.getCurrentColumn()->getColumnIndex(), 0);
    ASSERT_NE(app.getCurrentXsheet()->getXsheet()->getColumn(0), nullptr);
    EXPECT_NE(
        app.getCurrentXsheet()->getXsheet()->getColumn(0)->getZeraryFxColumn(),
        nullptr);
    EXPECT_EQ(app.getCurrentLevel()->getSimpleLevel(), nullptr);
    EXPECT_TRUE(panel->isEmpty());

    app.getCurrentColumn()->setColumnIndex(1);
    ASSERT_NE(app.getCurrentLevel()->getSimpleLevel(), nullptr);
    EXPECT_FALSE(panel->isEmpty());
    EXPECT_FALSE(panel->styles().empty());
    EXPECT_EQ(
        app.getCurrentTool()->getTool()->getTargetType() & TTool::VectorImage,
        TTool::VectorImage);
  }
}

TEST_F(ShellPaletteTest, WhatIsChosenIsDrawnWith) {
  drawSomething();
  const int before = undos();
  ASSERT_TRUE(panel->addStyle());
  EXPECT_EQ(undos(), before + 1);
  ASSERT_EQ(panel->styles().size(), 3u);
  const int added = panel->current();
  EXPECT_EQ(added, panel->styles()[2].id);
  EXPECT_TRUE(wasTold(Change::Styles));
  ASSERT_TRUE(panel->setColor(TPixel32(200, 30, 10)));
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  EXPECT_EQ(strokesOf(added), 1);
  EXPECT_EQ(strokesOf(1), 1);

  changes.clear();
  EXPECT_TRUE(panel->select(1));
  EXPECT_TRUE(wasTold(Change::Values));
  EXPECT_FALSE(wasTold(Change::Styles));
  EXPECT_EQ(panel->color(), TPixel32::Black);
  drawLine();
  EXPECT_EQ(strokesOf(1), 2);
  EXPECT_FALSE(panel->select(77));
  EXPECT_EQ(panel->current(), 1);
}

// Not to be drawn with any more, as nobody would see what with
TEST_F(ShellPaletteTest, AStyleThatIsGoneIsNotCurrent) {
  drawSomething();
  ASSERT_TRUE(panel->addStyle());
  const int added = panel->current();
  ASSERT_TRUE(document.undo());
  EXPECT_EQ(panel->styles().size(), 2u);
  EXPECT_EQ(panel->current(), 1);
  ASSERT_TRUE(document.redo());
  EXPECT_EQ(panel->styles().size(), 3u);
  EXPECT_TRUE(panel->select(added));
}

TEST_F(ShellPaletteTest, PagesFollowTheStyle) {
  drawSomething();
  ASSERT_TRUE(panel->addPage());
  EXPECT_EQ(panel->page(), 1);
  EXPECT_TRUE(panel->styles().empty());
  ASSERT_TRUE(panel->addStyle());
  ASSERT_EQ(panel->styles().size(), 1u);
  const int added = panel->current();
  EXPECT_EQ(palette()->getStylePage(added)->getIndex(), 1);

  EXPECT_TRUE(panel->showPage(0));
  EXPECT_EQ(panel->current(), added);  // to look is not to choose
  EXPECT_TRUE(panel->select(1));
  // a tool, or whoever, chooses one of the other page
  app.setCurrentLevelStyleIndex(added);
  EXPECT_EQ(panel->page(), 1);
  EXPECT_FALSE(panel->showPage(2));
  EXPECT_FALSE(panel->showPage(-1));

  ASSERT_TRUE(document.undo());  // the style
  ASSERT_TRUE(document.undo());  // the page
  EXPECT_EQ(panel->pages().size(), 1u);
  EXPECT_EQ(panel->page(), 0);
  EXPECT_EQ(panel->current(), 1);
}

TEST_F(ShellPaletteTest, NamesAreChangedAndUndone) {
  drawSomething();
  const int before = undos();
  EXPECT_FALSE(panel->renameStyle(1, L""));
  ASSERT_TRUE(panel->renameStyle(1, L"color_1"));
  EXPECT_EQ(undos(), before);
  ASSERT_TRUE(panel->renameStyle(1, L"\x58a8"));
  EXPECT_EQ(panel->styles()[1].name, L"\x58a8");
  const std::wstring page = panel->pages()[0];
  ASSERT_TRUE(panel->renamePage(0, page));
  EXPECT_EQ(undos(), before + 1);
  ASSERT_TRUE(panel->renamePage(0, L"faces"));
  EXPECT_EQ(panel->pages()[0], L"faces");
  EXPECT_EQ(undos(), before + 2);
  ASSERT_TRUE(document.undo());
  EXPECT_EQ(panel->pages()[0], page);
  ASSERT_TRUE(document.undo());
  EXPECT_EQ(panel->styles()[1].name, L"color_1");
}

//-----------------------------------------------------------------------------

TEST_F(ShellPaletteTest, ADragIsOneUndo) {
  for (int level : {PLI_XSHLEVEL, TZP_XSHLEVEL}) {
    asked.answer = DocumentHost::Answer::DontSave;
    ASSERT_TRUE(document.newScene());
    drawSomething(level);
    const TRaster32P black = drawn()->clone();
    const int before       = undos();
    for (int red = 10; red <= 250; red += 40) {
      ASSERT_TRUE(panel->setChannel(ShellPalette::Red, red, true));
      EXPECT_EQ(palette()->getStyle(1)->getMainColor(), TPixel32(red, 0, 0));
      EXPECT_EQ(panel->channel(ShellPalette::Red), red);
      EXPECT_EQ(undos(), before);
    }
    ASSERT_TRUE(panel->setChannel(ShellPalette::Red, 250));
    EXPECT_EQ(undos(), before + 1);
    EXPECT_EQ(panel->styles()[1].color, TPixel32(250, 0, 0));
    EXPECT_TRUE(document.isModified());
    const TRaster32P red = drawn()->clone();
    const auto same      = [](const TRaster32P &a, const TRaster32P &b) {
      for (int y = 0; y < a->getLy(); ++y)
        for (int x = 0; x < a->getLx(); ++x)
          if (a->pixels(y)[x] != b->pixels(y)[x]) return false;
      return true;
    };
    EXPECT_FALSE(same(black, red));
    ASSERT_TRUE(document.undo());
    EXPECT_EQ(panel->color(), TPixel32::Black);
    EXPECT_TRUE(same(black, drawn()));
    ASSERT_TRUE(document.redo());
    EXPECT_EQ(panel->color(), TPixel32(250, 0, 0));
    EXPECT_TRUE(same(red, drawn()));
  }
}

TEST_F(ShellPaletteTest, ADragThatEndsWhereItBeganIsNone) {
  drawSomething();
  const int before = undos();
  ASSERT_TRUE(panel->setColor(TPixel32::Red, true));
  ASSERT_TRUE(panel->setColor(TPixel32::Black, true));
  ASSERT_TRUE(panel->setColor(TPixel32::Black));
  EXPECT_EQ(undos(), before);
  ASSERT_TRUE(panel->setColor(TPixel32::Black));
  EXPECT_EQ(undos(), before);
}

// (a frame, a column or a style that is switched to while the button is down)
TEST_F(ShellPaletteTest, ADragThatIsCutOffWasNone) {
  drawSomething();
  ASSERT_TRUE(panel->addStyle());
  const int other  = panel->current();
  const int before = undos();
  ASSERT_TRUE(panel->select(1));
  ASSERT_TRUE(panel->setColor(TPixel32::Red, true));
  ASSERT_TRUE(panel->select(other));
  EXPECT_EQ(palette()->getStyle(1)->getMainColor(), TPixel32::Black);
  ASSERT_TRUE(panel->select(1));
  EXPECT_EQ(panel->color(), TPixel32::Black);

  TPaletteP of = palette();
  ASSERT_TRUE(panel->setColor(TPixel32::Red, true));
  document.stepColumn(1);
  EXPECT_TRUE(panel->isEmpty());
  EXPECT_EQ(of->getStyle(1)->getMainColor(), TPixel32::Black);
  EXPECT_EQ(undos(), before);
}

TEST_F(ShellPaletteTest, AGreyKeepsItsHue) {
  drawSomething();
  ASSERT_TRUE(panel->setWheelColor({210, 80, 60}));
  EXPECT_EQ(panel->color(), ColorWheel::toPixel({210, 80, 60}));
  ASSERT_TRUE(panel->setChannel(ShellPalette::Value, 0, true));
  EXPECT_EQ(panel->color(), TPixel32::Black);
  EXPECT_EQ(panel->channel(ShellPalette::Hue), 210);
  EXPECT_EQ(panel->channel(ShellPalette::Saturation), 80);
  ASSERT_TRUE(panel->setChannel(ShellPalette::Matte, 100, true));
  EXPECT_EQ(panel->channel(ShellPalette::Hue), 210);
  ASSERT_TRUE(panel->setChannel(ShellPalette::Value, 60));
  EXPECT_EQ(panel->color(), ColorWheel::toPixel({210, 80, 60}, 100));
  // the hue of a grey can be chosen before its saturation
  ASSERT_TRUE(panel->setColor(TPixel32(90, 90, 90)));
  EXPECT_EQ(panel->channel(ShellPalette::Hue), 0);
  const int before = undos();
  ASSERT_TRUE(panel->setChannel(ShellPalette::Hue, 120));
  EXPECT_EQ(undos(), before);
  EXPECT_EQ(panel->channel(ShellPalette::Hue), 120);
  // no more than there is
  ASSERT_TRUE(panel->setChannel(ShellPalette::Saturation, 400));
  EXPECT_EQ(panel->channel(ShellPalette::Saturation), 100);
  ASSERT_TRUE(panel->setChannel(ShellPalette::Red, -5));
  EXPECT_EQ(panel->channel(ShellPalette::Red), 0);
}

//-----------------------------------------------------------------------------

TEST_F(ShellPaletteTest, ALockedPaletteStaysAsItIs) {
  drawSomething();
  ASSERT_TRUE(panel->addStyle());
  palette()->setIsLocked(true);
  handle()->notifyPaletteLockChanged();
  EXPECT_TRUE(panel->isLocked());
  EXPECT_TRUE(panel->select(1));
  EXPECT_FALSE(panel->setColor(TPixel32::Red));
  EXPECT_FALSE(panel->setColor(TPixel32::Red, true));
  EXPECT_FALSE(panel->addStyle());
  EXPECT_FALSE(panel->addPage());
  EXPECT_FALSE(panel->renameStyle(1, L"a"));
  EXPECT_FALSE(panel->renamePage(0, L"a"));
  EXPECT_EQ(panel->color(), TPixel32::Black);
}

TEST_F(ShellPaletteTest, ATextureHasNoColorAndAPattern) {
  drawSomething();
  palette()->setStyle(
      1, new TTextureStyle(TRasterP(TRaster32P(8, 8)), TFilePath("a.bmp")));
  handle()->notifyColorStyleChanged(false);
  EXPECT_FALSE(panel->styles()[1].isPlain);
  EXPECT_EQ(panel->hasColor(), palette()->getStyle(1)->hasMainColor());
  const TRaster32P icon = panel->icon(1, TDimension(26, 16));
  ASSERT_TRUE(icon);
  EXPECT_EQ(icon->getSize(), TDimension(26, 16));
}

TEST_F(ShellPaletteTest, AnAnimatedPaletteIsOfTheFrame) {
  drawSomething();
  xsheet()->setCell(9, 0, xsheet()->getCell(0, 0));
  xsheet()->updateFrameCount();
  app.getCurrentXsheet()->notifyXsheetChanged();
  palette()->setFrame(0);
  palette()->setKeyframe(1, 0);
  palette()->setFrame(9);
  palette()->getStyle(1)->setMainColor(TPixel32(180, 0, 0));
  palette()->setKeyframe(1, 9);
  palette()->setFrame(0);
  handle()->notifyPaletteChanged();
  EXPECT_EQ(panel->color(), TPixel32::Black);
  app.getCurrentFrame()->setFrame(9);
  ASSERT_FALSE(panel->isEmpty());
  EXPECT_EQ(panel->color(), TPixel32(180, 0, 0));
  // a key is changed with the colour, and put back with it
  ASSERT_TRUE(panel->setColor(TPixel32(0, 90, 0)));
  app.getCurrentFrame()->setFrame(0);
  EXPECT_EQ(panel->color(), TPixel32::Black);
  app.getCurrentFrame()->setFrame(9);
  EXPECT_EQ(panel->color(), TPixel32(0, 90, 0));
  ASSERT_TRUE(document.undo());
  app.getCurrentFrame()->setFrame(0);
  app.getCurrentFrame()->setFrame(9);
  EXPECT_EQ(panel->color(), TPixel32(180, 0, 0));
}

//-----------------------------------------------------------------------------

// Whatever is done in whatever order, the panel shows what the palette is,
// and all of it can be undone and done again
TEST_F(ShellPaletteTest, AtRandom) {
  for (unsigned seed = 0; seed < 12; ++seed) {
    SCOPED_TRACE(seed);
    asked.answer = DocumentHost::Answer::DontSave;
    ASSERT_TRUE(document.newScene());
    drawSomething(seed % 2 ? TZP_XSHLEVEL : PLI_XSHLEVEL);
    std::mt19937 random(seed);
    const auto upTo  = [&](int n) { return int(random() % unsigned(n)); };
    const auto check = [&] {
      TPalette *p = palette();
      if (!p) {  // (the drawing is undone, and its level)
        ASSERT_TRUE(panel->isEmpty());
        ASSERT_TRUE(panel->styles().empty());
        return;
      }
      ASSERT_EQ((int)panel->pages().size(), p->getPageCount());
      TPalette::Page *page = p->getPage(panel->page());
      ASSERT_NE(page, nullptr);
      ASSERT_EQ((int)panel->styles().size(), page->getStyleCount());
      for (int i = 0; i < page->getStyleCount(); ++i) {
        ASSERT_EQ(panel->styles()[i].id, page->getStyleId(i));
        ASSERT_EQ(panel->styles()[i].name, page->getStyle(i)->getName());
        ASSERT_EQ(panel->styles()[i].color, page->getStyle(i)->getMainColor());
      }
      ASSERT_NE(p->getStylePage(panel->current()), nullptr);
      if (panel->hasColor())
        ASSERT_EQ(panel->color(),
                  p->getStyle(panel->current())->getMainColor());
    };
    for (int i = 0; i < 60; ++i) {
      const std::vector<ShellPaletteStyle> &styles = panel->styles();
      switch (upTo(10)) {
      case 0:
        panel->addStyle();
        break;
      case 1:
        panel->addPage();
        break;
      case 2:
        panel->showPage(upTo((int)panel->pages().size() + 1));
        break;
      case 3:
      case 4:
        if (!styles.empty()) panel->select(styles[upTo((int)styles.size())].id);
        break;
      case 5:
        if (!styles.empty())
          panel->renameStyle(styles[upTo((int)styles.size())].id,
                             L"n" + std::to_wstring(i));
        break;
      case 6:
        for (int k = upTo(4); k >= 0; --k)
          panel->setChannel(ShellPalette::Channel(upTo(7)), upTo(256), k > 0);
        break;
      case 7:
        panel->setColor(TPixel32(upTo(256), upTo(256), upTo(256), upTo(256)),
                        upTo(4) == 0);
        break;
      case 8:
        document.undo();
        break;
      default:
        document.redo();
        break;
      }
      ASSERT_NO_FATAL_FAILURE(check());
    }
    while (document.undo()) ASSERT_NO_FATAL_FAILURE(check());
    while (document.redo()) ASSERT_NO_FATAL_FAILURE(check());
  }
}
