// Where the cells of the timeline are in a view (ShellTimelineLayout).

#include "shell_test_env.h"

#include "shell/shelltimelinelayout.h"

#include "toonz/txshcell.h"
#include "toonz/txsheet.h"

using namespace shell_test;

namespace {

class ShellTimelineLayoutTest : public ShellTest {
public:
  ShellTimelineLayout layout;
};

TEST_F(ShellTimelineLayoutTest, TheRulerHasTwoLinesOfMarksAndTheNumbers) {
  typedef ShellTimelineLayout::OnRuler OnRuler;
  EXPECT_EQ(OnRuler::Fixed, layout.onRulerAt(0));
  EXPECT_EQ(OnRuler::Fixed, layout.onRulerAt(0.5 * layout.markHeight - 1));
  EXPECT_EQ(OnRuler::Moving, layout.onRulerAt(0.5 * layout.markHeight));
  // the ends of what is played are on the numbers
  EXPECT_EQ(OnRuler::Range, layout.onRulerAt(layout.markHeight));
  EXPECT_EQ(OnRuler::Numbers,
            layout.onRulerAt(layout.markHeight + layout.rangeHeight));
  // where there is no onion skin
  layout.markHeight = 0;
  EXPECT_EQ(OnRuler::Range, layout.onRulerAt(0));
}

TEST_F(ShellTimelineLayoutTest, HasRoomForTheSceneAndAnEmptyLayerOnTop) {
  ShellTimeline line(app, nullptr);
  layout.fit(line, 6, 40);
  EXPECT_EQ(6, layout.layers);
  EXPECT_EQ(41, layout.frames);
  // the first column is at the bottom
  EXPECT_EQ(5 * layout.layerHeight, layout.y(0));
  EXPECT_EQ(0, layout.y(5));

  TXshLevel *level =
      app.getCurrentScene()->getScene()->createNewLevel(PLI_XSHLEVEL, L"a");
  for (int c = 0; c < 9; ++c)
    app.getCurrentXsheet()->getXsheet()->setCell(11, c,
                                                 TXshCell(level, TFrameId(1)));
  app.getCurrentXsheet()->getXsheet()->updateFrameCount();
  layout.fit(line, 6, 40);
  EXPECT_EQ(10, layout.layers);
  EXPECT_EQ(12 + 40, layout.frames);

  // wherever one goes there is a place for it
  line.setCurrentRow(99);
  line.setCurrentColumn(20);
  layout.fit(line, 6, -1);
  EXPECT_EQ(21, layout.layers);
  EXPECT_EQ(100, layout.frames);
}

TEST_F(ShellTimelineLayoutTest, FindsTheCellAtEveryPlace) {
  layout.layers = 7, layout.frames = 30;
  for (int row = 0; row < layout.frames; ++row)
    for (double in : {0., 0.5, 0.999})
      EXPECT_EQ(row, layout.rowAt(layout.x(row) + in * layout.frameWidth));
  for (int column = 0; column < layout.layers; ++column)
    for (double in : {0., 0.5, 0.999})
      EXPECT_EQ(column,
                layout.columnAt(layout.y(column) + in * layout.layerHeight));
  // beside them there is none
  EXPECT_EQ(-1, layout.rowAt(-0.1));
  EXPECT_EQ(30, layout.rowAt(layout.width()));
  EXPECT_EQ(7, layout.columnAt(-0.1));
  EXPECT_EQ(-1, layout.columnAt(layout.height()));
}

TEST_F(ShellTimelineLayoutTest, IsZoomed) {
  EXPECT_EQ(4, ShellTimelineLayout::nearestWidth(0));
  EXPECT_EQ(17, ShellTimelineLayout::nearestWidth(17.4));
  EXPECT_EQ(48, ShellTimelineLayout::nearestWidth(1000));
  // what is 100 from the left stays there
  const double left = 720, at = 100, row = (left + at) / layout.frameWidth;
  for (double width : {4., 18., 48.}) {
    const double now          = layout.leftAfter(width, left, at);
    ShellTimelineLayout other = layout;
    other.frameWidth          = width;
    EXPECT_NEAR(at, row * width - now, 1e-9);
    // the numbers do not run into each other, and are never far apart
    EXPECT_LE(40, other.numbersEvery() * width);
    EXPECT_GE(200, other.numbersEvery() * width);
  }
  EXPECT_EQ(5, layout.numbersEvery());
}

TEST_F(ShellTimelineLayoutTest, FindsWhatThePointerTakesHoldOf) {
  typedef ShellTimeline::Grip Grip;
  ShellTimeline line(app, nullptr);
  const auto layerOf = [&](int column) { return line.layer(column); };
  TXshLevel *level =
      app.getCurrentScene()->getScene()->createNewLevel(PLI_XSHLEVEL, L"a");
  for (int row : {2, 3, 4})
    app.getCurrentXsheet()->getXsheet()->setCell(row, 0,
                                                 TXshCell(level, TFrameId(1)));
  app.getCurrentXsheet()->getXsheet()->updateFrameCount();
  layout.fit(line, 6, 40);
  const auto gripAt = [&](double x, double y, bool isCommandDown = false) {
    return layout.holdAt(line, layerOf, x, y, isCommandDown).grip;
  };
  const double top = layout.y(0), in3 = layout.x(3) + 5;

  // along the upper edge, where there is something
  EXPECT_EQ(Grip::Block, gripAt(in3, top));
  EXPECT_EQ(Grip::Block, gripAt(in3, top + layout.gripHeight - 0.1));
  EXPECT_EQ(Grip::Cell, gripAt(in3, top + layout.gripHeight));
  EXPECT_EQ(Grip::Cell, gripAt(layout.x(1) + 5, top + 1));
  EXPECT_EQ(Grip::Cell, gripAt(in3, layout.y(1) + 1));
  const ShellTimelineLayout::Hold hold =
      layout.holdAt(line, layerOf, in3, top + 1, false);
  EXPECT_EQ(3, hold.row);
  EXPECT_EQ(0, hold.column);

  // the tab is beside what is selected, and only then
  const double after  = layout.x(5) + 0.5 * layout.tabWidth,
               before = layout.x(2) - 0.5 * layout.tabWidth,
               middle = top + 0.5 * layout.layerHeight + 2;
  EXPECT_EQ(Grip::Cell, gripAt(after, middle));
  line.press(Grip::Block, 3, 0);
  line.release();
  EXPECT_EQ(Grip::End, gripAt(after, middle));
  EXPECT_EQ(Grip::Cell, gripAt(layout.x(5) + layout.tabWidth, middle));
  EXPECT_EQ(Grip::Cell, gripAt(before, middle));
  EXPECT_EQ(Grip::Start, gripAt(before, middle, true));

  // what is taken hold of there does it
  ASSERT_TRUE(line.press(Grip::End, 5, 0));
  line.drag(8, 0);
  line.release();
  EXPECT_EQ(7, line.selection().r1);
  EXPECT_EQ(8, line.rowCount());

  // beside all of it
  EXPECT_EQ(0, layout.holdAt(line, layerOf, -10, -10, false).row);
  EXPECT_EQ(layout.layers - 1,
            layout.holdAt(line, layerOf, -10, -10, false).column);
  EXPECT_EQ(0, layout.holdAt(line, layerOf, 0, 1e4, false).column);

  // of an empty cell that is selected there is nothing before it
  line.press(Grip::Cell, 1, 0);
  line.release();
  EXPECT_FALSE(ShellTimelineLayout::hasStart(line, layerOf));
}

}  // namespace
