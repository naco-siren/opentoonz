// The options of the tools as the shells' controls get them (core/shell,
// ShellToolOptions). None of the values a user can choose or type in, nor any
// combination of them, may be too much for the tools.

#include "shell_test_env.h"

#include "shell/shelltooloptions.h"

#include "tproperty.h"
#include "tstroke.h"
#include "tpalette.h"
#include "ttoonzimage.h"
#include "tundo.h"
#include "tvectorimage.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <random>
#include <thread>

using namespace shell_test;

namespace {

typedef ShellToolOption Option;
typedef ShellToolOptions::Change Change;

// All that the native shells have a button for
const char *const kTools[] = {T_Selection,
                              T_Brush,
                              T_Geometric,
                              T_Fill,
                              T_PaintBrush,
                              T_Eraser,
                              T_Tape,
                              T_Finger,
                              T_StylePicker,
                              T_RGBPicker,
                              T_Pinch,
                              T_Pump,
                              T_Magnet,
                              T_Bender,
                              T_Iron,
                              T_Cutter,
                              T_ControlPointEditor,
                              T_Zoom,
                              T_Rotate,
                              T_Hand};
const int kLevels[]        = {PLI_XSHLEVEL, TZP_XSHLEVEL, OVL_XSHLEVEL};

class ShellToolOptionsTest : public ShellTest {
public:
  std::vector<Change> changes;
  ShellToolOptions options{app, [this](Change c) { changes.push_back(c); }};

  void use(const char *tool, int level = PLI_XSHLEVEL) {
    putBack();
    Preferences::instance()->setValue(DefLevelType, level);
    asked.answer = DocumentHost::Answer::DontSave;
    ASSERT_TRUE(document.newScene());
    app.getCurrentTool()->setTool(T_Brush);
    drawLine();  // makes the level
    app.getCurrentTool()->setTool(tool);
    keep();
    changes.clear();
  }

  // The tools are the process's, and what is set stays: as it was, for the
  // next test
  std::map<TPropertyGroup *,
           std::pair<TTool *, std::unique_ptr<TPropertyGroup>>>
      kept;
  void keep() {
    TTool *tool = app.getCurrentTool()->getTool();
    for (int i = 0; i < 2; ++i)
      if (TPropertyGroup *g = tool->getProperties(i))
        if (!kept.count(g))
          kept[g] = {tool, std::unique_ptr<TPropertyGroup>(g->clone())};
  }
  void putBack() {
    for (const auto &k : kept) {
      k.first->setProperties(k.second.second.get());
      for (int i = 0; i < k.first->getPropertyCount(); ++i)
        if (k.first->getProperty(i)->getName() != "Preset:")
          k.second.first->onPropertyChanged(k.first->getProperty(i)->getName(),
                                            false);
    }
  }
  void TearDown() override {
    putBack();
    asked.answer = DocumentHost::Answer::DontSave;
    document.newScene();
  }
  const Option &option(const std::string &id) const {
    static const Option none;
    const Option *o = options.find(id);
    EXPECT_TRUE(o) << id;
    return o ? *o : none;
  }
  TProperty *property(const std::string &id) const {
    TTool *tool = app.getCurrentTool()->getTool();
    for (int i = 0; i < 2; ++i)
      if (TPropertyGroup *g = tool->getProperties(i))
        if (TProperty *p = g->getProperty(id)) return p;
    return nullptr;
  }
};

}  // namespace

TEST_F(ShellToolOptionsTest, AreThoseOfTheToolForTheLevel) {
  use(T_Brush);
  const Option &size = option("Size");
  EXPECT_EQ(size.kind, Option::Number);
  EXPECT_TRUE(size.isPair);
  EXPECT_FALSE(size.isWhole);
  EXPECT_FALSE(size.label.empty());
  EXPECT_EQ(option("Pressure").kind, Option::Toggle);
  EXPECT_EQ(option("Cap").kind, Option::Choice);  // of the second group
  EXPECT_EQ(option("Cap").choices.size(), 3u);

  // the same tool for another level is another one
  app.getCurrentTool()->setTool(T_Hand);
  EXPECT_EQ(changes, std::vector<Change>{Change::Options});
  EXPECT_TRUE(options.options().empty());
  use(T_Brush, TZP_XSHLEVEL);
  EXPECT_TRUE(options.find("Hardness:"));
  EXPECT_FALSE(options.find("Cap"));
}

TEST_F(ShellToolOptionsTest, TheOtherOneOfAPairGoesAlong) {
  use(T_Brush);
  ASSERT_TRUE(options.setNumber("Size", 3, false));
  ASSERT_TRUE(options.setNumber("Size", 8, true));
  EXPECT_EQ(option("Size").value, 3);
  EXPECT_EQ(option("Size").second, 8);
  ASSERT_TRUE(options.setNumber("Size", 12, false));
  EXPECT_EQ(option("Size").value, 12);
  EXPECT_EQ(option("Size").second, 12);
  ASSERT_TRUE(options.setNumber("Size", 5, true));
  EXPECT_EQ(option("Size").value, 5);
  EXPECT_EQ(option("Size").second, 5);
}

TEST_F(ShellToolOptionsTest, WhatCannotBeBecomesTheNearestThatCan) {
  const double inf = std::numeric_limits<double>::infinity();
  for (int level : kLevels)
    for (const char *tool : kTools) {
      use(tool, level);
      const std::vector<Option> all = options.options();
      for (const Option &was : all) {
        SCOPED_TRACE(std::string(tool) + ", " + was.id);
        EXPECT_EQ(options.setOn(was.id, true), was.kind == Option::Toggle);
        EXPECT_EQ(options.setText(was.id, L"1"), was.kind == Option::Text);
        EXPECT_FALSE(options.choose(was.id, -1));
        EXPECT_FALSE(options.choose(was.id, int(was.choices.size())));
        EXPECT_FALSE(options.setNumber(was.id, std::nan("")));
        const bool isNumber = was.kind == Option::Number;
        EXPECT_EQ(options.setNumber(was.id, inf, true), was.isPair);
        ASSERT_EQ(options.setNumber(was.id, -inf), isNumber);
        if (!isNumber) continue;
        EXPECT_EQ(option(was.id).value, was.least);
        ASSERT_TRUE(options.setNumber(was.id, inf));
        EXPECT_EQ(option(was.id).value, was.most);
      }
    }
}

TEST_F(ShellToolOptionsTest, TheToolIsToldAndSoAreTheControls) {
  use(T_Brush);
  options.setNumber("Accuracy:", 20);
  options.setNumber("Accuracy:", 20.25);
  EXPECT_EQ(changes.back(), Change::Values);
  changes.clear();
  options.setNumber("Accuracy:", 20.25);  // nothing new
  EXPECT_TRUE(changes.empty());

  // the tool, or another part of the program, changes one
  dynamic_cast<TDoubleProperty *>(property("Accuracy:"))->setValue(33);
  app.getCurrentTool()->notifyToolChanged();
  EXPECT_EQ(changes, std::vector<Change>{Change::Values});
  EXPECT_EQ(option("Accuracy:").value, 33);
}

TEST_F(ShellToolOptionsTest, NotWhileTheToolIsAtWork) {
  use(T_Brush);
  options.setNumber("Accuracy:", 20);
  press(100, 100);
  drag(150, 150);
  EXPECT_FALSE(options.setNumber("Accuracy:", 30));
  EXPECT_FALSE(options.setOn("Pressure", true));
  release(150, 150);
  EXPECT_TRUE(options.setNumber("Accuracy:", 30));
  EXPECT_FALSE(options.setNumber("no such option", 1));
}

TEST_F(ShellToolOptionsTest, ALineIsAsThickAsItSays) {
  use(T_Brush);
  options.setOn("Pressure", false);
  while (document.undo()) {
  }
  const TRaster32P empty = picture();
  const auto drawn       = [&] {
    int n                    = 0;
    const TRaster32P picture = this->picture();
    for (int y = 0; y < picture->getLy(); ++y)
      for (int x = 0; x < picture->getLx(); ++x)
        n += picture->pixels(y)[x] != empty->pixels(y)[x];
    return n;
  };
  options.setNumber("Size", 1, true);
  drawLine();
  const int thin = drawn();
  while (document.undo()) {
  }
  options.setNumber("Size", 30, true);
  drawLine();
  EXPECT_GT(thin, 0);
  EXPECT_GT(drawn(), 3 * thin);
}

// While an option is dragged only the drawing of the tool is looked at, and
// the others when that is over: the time is for them, not for the drag
TEST_F(ShellToolOptionsTest, TheSceneIsLookedAtAfterADrag) {
  use(T_Brush);
  document.stepFrame(-app.getCurrentFrame()->getFrame());
  // another column, whose drawing changes without a word
  const int another = xsheet()->getColumnCount();
  TXshSimpleLevel *sl =
      app.getCurrentScene()
          ->getScene()
          ->createNewLevel(PLI_XSHLEVEL, L"another", TDimension(), 0)
          ->getSimpleLevel();
  const TVectorImageP image = new TVectorImage;
  const auto line           = [&](double y) {
    TStroke *stroke = new TStroke(std::vector<TThickPoint>{
        TThickPoint(-90, y, 5), TThickPoint(0, y, 5), TThickPoint(90, y, 5)});
    stroke->setStyle(1);
    image->addStroke(stroke);
  };
  line(100);
  sl->setFrame(TFrameId(1), image.getPointer());
  xsheet()->setCell(0, another, TXshCell(sl, TFrameId(1)));
  app.getCurrentXsheet()->notifyXsheetChanged();
  for (int i = 0; i < 2; ++i) {  // at rest
    ASSERT_TRUE(viewport.draw());
    picture();
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
  }
  const TRaster32P before = picture();
  const auto isAsBefore   = [&] {
    const TRaster32P now = picture();
    for (int y = 0; y < now->getLy(); ++y)
      for (int x = 0; x < now->getLx(); ++x)
        if (now->pixels(y)[x] != before->pixels(y)[x]) return false;
    return true;
  };

  line(140);
  viewport.setPause(600);  // (however slow this is)
  for (int i = 1; i <= 5; ++i) {
    window.redraws = 0;
    ASSERT_TRUE(options.setNumber("Accuracy:", 10 * i, false, i < 5));
    EXPECT_GT(window.redraws, 0);
    window.nextRedraw = 0;
    ASSERT_TRUE(viewport.draw());
    EXPECT_TRUE(isAsBefore());
    EXPECT_GT(window.nextRedraw, 0);
  }
  viewport.setPause(0);
  ASSERT_TRUE(viewport.draw());
  EXPECT_FALSE(isAsBefore());
}

// A shape without any size is none, and its undo is not of the stroke before
TEST_F(ShellToolOptionsTest, AShapeOfNoSizeLeavesTheOthersAlone) {
  use(T_Brush);
  drawLine();
  const auto strokes = [&] {
    TVectorImageP image = app.getCurrentLevel()->getSimpleLevel()->getFrame(
        app.getCurrentXsheet()->getXsheet()->getCell(0, 0).getFrameId(), false);
    return image ? int(image->getStrokeCount()) : -1;
  };
  const int before = strokes();
  ASSERT_GT(before, 0);
  app.getCurrentTool()->setTool(T_Geometric);
  keep();
  ASSERT_TRUE(options.setNumber("Size:", 0));
  const std::vector<std::wstring> &shapes = option("Shape:").choices;
  const auto polygon = std::find(shapes.begin(), shapes.end(), L"Polygon");
  ASSERT_NE(polygon, shapes.end());
  ASSERT_TRUE(options.choose("Shape:", int(polygon - shapes.begin())));
  ASSERT_TRUE(options.setOn("rotate", true));
  const int history = TUndoManager::manager()->getHistoryCount();
  for (int i = 0; i < 2; ++i) {  // drawn, then turned
    press(200, 200);
    release(200, 200);
  }
  EXPECT_EQ(strokes(), before);
  EXPECT_EQ(TUndoManager::manager()->getHistoryCount(), history);
}

// Picked where there is no picture: that is no style, and none is painted that
// the palette does not have
TEST_F(ShellToolOptionsTest, NothingIsPickedOutOfThePicture) {
  use(T_Brush, TZP_XSHLEVEL);
  drawLine();
  app.getCurrentTool()->setTool(T_PaintBrush);
  keep();
  ASSERT_TRUE(options.setNumber("Size:", 60));
  ASSERT_TRUE(options.setOn("Pick", true));
  viewport.zoom(TPointD(Lx / 2, Ly / 2), 0.1);
  const int style = app.getCurrentLevelStyleIndex();
  press(3, 3);
  EXPECT_EQ(app.getCurrentLevelStyleIndex(), style);
  drag(Lx / 2, Ly / 2);
  drag(Lx / 2 + 20, Ly / 2);
  release(Lx / 2 + 20, Ly / 2);
  EXPECT_EQ(app.getCurrentLevelStyleIndex(), style);
  TXshSimpleLevel *sl    = app.getCurrentLevel()->getSimpleLevel();
  const TToonzImageP ti  = sl->getFrame(sl->getFirstFid(), false);
  const TRasterCM32P ras = ti->getRaster();
  const int styles       = sl->getPalette()->getStyleCount();
  int strange            = 0;
  for (int y = 0; y < ras->getLy(); ++y)
    for (int x = 0; x < ras->getLx(); ++x)
      strange += ras->pixels(y)[x].getInk() >= styles ||
                 ras->pixels(y)[x].getPaint() >= styles;
  EXPECT_EQ(strange, 0);
}

TEST_F(ShellToolOptionsTest, SlidersGoThereAndBack) {
  Option o;
  o.least = 2, o.most = 102;
  for (bool isLinear : {true, false}) {
    o.isLinear = isLinear;
    EXPECT_EQ(o.placeOf(-5), 0);
    EXPECT_EQ(o.placeOf(o.least), 0);
    EXPECT_DOUBLE_EQ(o.placeOf(o.most), 1);
    EXPECT_DOUBLE_EQ(o.placeOf(1e9), 1);
    double before = -1;
    for (int i = 0; i <= 100; ++i) {
      const double number = o.numberAt(0.01 * i);
      EXPECT_GT(number, before);
      EXPECT_NEAR(o.placeOf(number), 0.01 * i, 2e-3);
      before = number;
    }
  }
  EXPECT_DOUBLE_EQ(o.numberAt(0.5), 4);  // half of it for a fiftieth
  o.isWhole = true;
  EXPECT_EQ(o.numberAt(0.3), 3);
}

//-----------------------------------------------------------------------------

namespace {

class RandomOptions : public ShellToolOptionsTest,
                      public ::testing::WithParamInterface<int> {
public:
  std::mt19937 random;
  int any(int n) { return int(random() % unsigned(n)); }

  void setSomething() {
    if (options.options().empty()) return;
    const Option o = options.options()[any(int(options.options().size()))];
    SCOPED_TRACE(o.id);
    switch (o.kind) {
    case Option::Number: {
      // not the largest, or not for long: a stroke a thousand pixels wide takes
      // seconds, and minutes under TSan
      const double far    = 1000 * (std::fabs(o.least) + std::fabs(o.most) + 1),
                   place  = 0.0005 * any(1001);
      const double number = any(40) == 0   ? far
                            : any(10) == 0 ? -far
                            : any(10) == 0 ? o.least
                                           : o.numberAt(place * place);
      const bool isSecond = o.isPair && any(2);
      options.setNumber(o.id, number, isSecond, any(3) == 0);
      const Option now = option(o.id);
      EXPECT_GE(now.value, o.least);
      if (o.isPair) EXPECT_LE(now.value, now.second);
      if (number == far)
        options.setNumber(o.id, o.numberAt(place * place), isSecond, true);
      break;
    }
    case Option::Toggle:
      options.setOn(o.id, any(2) != 0);
      break;
    case Option::Choice:
      options.choose(o.id, any(int(o.choices.size()) + 2) - 1);
      break;
    case Option::Text: {
      const wchar_t *const texts[] = {
          L"",   L"current", L"1",    L"0",
          L"-3", L"99",      L"4095", L"99999999999999999999",
          L"a b"};
      options.setText(o.id, texts[any(9)]);
      break;
    }
    }
  }
  void work() {
    viewport.enter();
    double x = any(Lx), y = any(Ly);
    viewport.move(at(x, y));
    const bool isRight = any(12) == 0;
    const auto button =
        isRight ? TMouseEvent::RightButton : TMouseEvent::LeftButton;
    press(x, y, button);
    for (int n = any(8); n > 0; --n) {
      x += any(121) - 60, y += any(121) - 60;
      drag(x, y, button);
    }
    release(x, y, button);
    if (any(4) == 0) viewport.doubleClick(at(x, y, button, button));
    if (any(4) == 0) viewport.release(at(x, y, button));
    if (any(5) == 0) viewport.leave();
  }
};

}  // namespace

// Every tool on every kind of level, with any options, one after the other:
// nothing is thrown, nothing crashes, and all of it can be taken back
TEST_P(RandomOptions, AreNotTooMuchForTheTools) {
  random.seed(unsigned(GetParam()));
  for (int level : kLevels)
    for (const char *tool : kTools) {
      SCOPED_TRACE(std::string(tool) + " on a level of type " +
                   std::to_string(level) + ", seed " +
                   std::to_string(GetParam()));
      use(tool, level);
      for (int i = 0; i < 8; ++i) {
        for (int n = any(5); n >= 0; --n) ASSERT_NO_THROW(setSomething());
        ASSERT_NO_THROW(work());
        if (any(6) == 0) document.undo();
        if (any(6) == 0) document.redo();
        if (any(8) == 0) document.stepFrame(any(3) - 1);
        ASSERT_NO_THROW(picture());
      }
      while (document.undo()) {
      }
      ASSERT_NO_THROW(picture());
    }
}

INSTANTIATE_TEST_SUITE_P(Seeds, RandomOptions, ::testing::Range(1, 9));
