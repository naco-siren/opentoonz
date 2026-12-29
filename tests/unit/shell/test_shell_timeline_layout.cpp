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

}  // namespace
