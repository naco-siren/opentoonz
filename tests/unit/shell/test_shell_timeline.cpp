// The xsheet as the shells' timeline gets it (core/shell, ShellTimeline): what
// is shown, what is selected, the pointer and the commands, and their undo.
// That the commands do what the Qt application's do, bit for bit, is checked
// by tools/appdrive/native.py.

#include "shell_test_env.h"

#include "shell/shelltimeline.h"

#include "toonz/levelset.h"
#include "toonz/toonzscene.h"
#include "toonz/tselectionhandlecore.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txshcell.h"
#include "toonz/txshcolumn.h"
#include "toonz/txsheet.h"
#include "toonz/txshsimplelevel.h"

#include "tconvert.h"
#include "tundo.h"
#include "tvectorimage.h"

#include <algorithm>
#include <memory>
#include <random>
#include <sstream>
#include <string>

using namespace shell_test;

namespace {

typedef ShellTimeline::Change Change;
typedef ShellTimeline::Grip Grip;
typedef ShellTimelineLayer::Kind Kind;

class ShellTimelineTest : public ShellTest {
public:
  std::vector<Change> changes;
  std::unique_ptr<ShellTimeline> line;

  void SetUp() override {
    ShellTest::SetUp();
    asked.answer = DocumentHost::Answer::DontSave;
    line.reset(
        new ShellTimeline(app, [this](Change c) { changes.push_back(c); }));
  }
  void TearDown() override {
    line.reset();
    ShellTest::TearDown();
  }

  // "a1 a1 - a2": from the first row on; a level for each letter
  void put(int column, const std::string &text) {
    std::istringstream words(text);
    int row = 0;
    for (std::string w; words >> w; ++row) {
      if (w == "-") continue;
      const std::wstring name(1, w[0]);
      ToonzScene *scene = app.getCurrentScene()->getScene();
      TXshLevel *level  = scene->getLevelSet()->getLevel(name);
      if (!level) level = scene->createNewLevel(PLI_XSHLEVEL, name);
      const TFrameId frame(std::stoi(w.substr(1)));
      TXshSimpleLevel *sl = level->getSimpleLevel();
      if (!sl->isFid(frame)) sl->setFrame(frame, new TVectorImage);
      xsheet()->setCell(row, column, TXshCell(level, frame));
    }
    xsheet()->updateFrameCount();
    app.getCurrentXsheet()->notifyXsheetChanged();
    changes.clear();
  }
  std::string cells(int column) const {
    std::string s;
    int r0, r1;
    if (!xsheet()->getCellRange(column, r0, r1)) return s;
    for (int r = 0; r <= r1; ++r) {
      const TXshCell c = xsheet()->getCell(r, column);
      if (r) s += ' ';
      s += c.isEmpty() ? std::string("-")
                       : ::to_string(c.m_level->getName()) +
                             std::to_string(c.m_frameId.getNumber());
    }
    return s;
  }
  // "0-1 a1": the rows, < and > where it goes on, * where a level begins
  std::string spans(int column, int from, int to) const {
    std::string s;
    for (const ShellTimelineSpan &span : line->spans(column, from, to)) {
      if (!s.empty()) s += ", ";
      s += (span.isBegun ? "<" : "") + std::to_string(span.from) + "-" +
           std::to_string(span.to) + (span.isGoingOn ? ">" : "") + " " +
           ::to_string(span.cell.m_level->getName()) +
           std::to_string(span.cell.m_frameId.getNumber()) +
           (span.isFirstOfLevel ? "*" : "");
    }
    return s;
  }
  std::string selected() const {
    const ShellCells c = line->selection();
    if (c.isEmpty()) return "none";
    return std::to_string(c.r0) + "," + std::to_string(c.c0) + "-" +
           std::to_string(c.r1) + "," + std::to_string(c.c1);
  }
  void select(int r0, int c0, int r1, int c1) {
    ASSERT_TRUE(line->press(Grip::Cell, r0, c0));
    line->drag(r1, c1);
    line->release();
  }
  bool wasTold(Change change) const {
    return std::find(changes.begin(), changes.end(), change) != changes.end();
  }
  int undos() const { return TUndoManager::manager()->getHistoryCount(); }
  static ShellTimeline::Keys with(bool shift, bool command, bool option) {
    ShellTimeline::Keys keys;
    keys.shift = shift, keys.command = command, keys.option = option;
    return keys;
  }
};

}  // namespace

//-----------------------------------------------------------------------------
// What is shown

TEST_F(ShellTimelineTest, ANewSceneHasNothingInIt) {
  EXPECT_EQ(line->rowCount(), 0);
  EXPECT_EQ(line->layer(0).kind, Kind::Empty);
  EXPECT_EQ(line->layer(0).name, L"Col1");
  EXPECT_TRUE(line->spans(0, 0, 100).empty());
  EXPECT_EQ(selected(), "none");
  EXPECT_FALSE(line->setVisible(0, false));
  EXPECT_FALSE(line->setLocked(0, true));
}

TEST_F(ShellTimelineTest, SpansAreWhatIsHeld) {
  put(0, "a1 a1 a2 - b1 b1 b1");
  EXPECT_EQ(spans(0, 0, 100), "0-1 a1*, 2-2 a2, 4-6 b1*");
  EXPECT_EQ(spans(0, 1, 5), "<1-1 a1, 2-2 a2, 4-5> b1*");
  EXPECT_EQ(spans(0, 5, 5), "<5-5> b1");
  EXPECT_EQ(spans(0, 3, 3), "");
  EXPECT_EQ(spans(0, 7, 9), "");
  EXPECT_EQ(spans(1, 0, 9), "");
  EXPECT_EQ(spans(-1, 0, 9), "");
}

TEST_F(ShellTimelineTest, DrawingMakesCells) {
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  EXPECT_TRUE(wasTold(Change::Cells));
  EXPECT_EQ(line->rowCount(), 1);
  EXPECT_EQ(line->layer(0).kind, Kind::Drawings);
  line->setCurrentRow(3);
  drawLine();
  // the ones between hold the first drawing
  const std::vector<ShellTimelineSpan> spans = line->spans(0, 0, 9);
  ASSERT_EQ(spans.size(), 2u);
  EXPECT_EQ(spans[0].to, 2);
  EXPECT_EQ(spans[1].from, 3);
}

TEST_F(ShellTimelineTest, LookingMakesNoObjects) {
  put(0, "a1");
  TStageObjectTree *tree = xsheet()->getStageObjectTree();
  const int count        = tree->getStageObjectCount();
  for (int c = 0; c < 20; ++c) line->layer(c), line->keyframes(c, 0, 9);
  EXPECT_EQ(tree->getStageObjectCount(), count);
}

TEST_F(ShellTimelineTest, KeyframesOfTheColumn) {
  put(0, "a1 a1 a1 a1 a1");
  EXPECT_TRUE(line->keyframes(0, 0, 9).empty());
  TStageObject *object = xsheet()->getStageObject(TStageObjectId::ColumnId(0));
  object->setKeyframeWithoutUndo(1);
  object->setKeyframeWithoutUndo(4);
  EXPECT_EQ(line->keyframes(0, 0, 9), (std::vector<int>{1, 4}));
  EXPECT_EQ(line->keyframes(0, 2, 9), (std::vector<int>{4}));
}

TEST_F(ShellTimelineTest, WhatIsNotDrawingsIsOnlyShown) {
  const struct {
    const char *scene;
    Kind kind;
  } scenes[] = {{"sound_column", Kind::Sound},
                {"subxsheet", Kind::Subsheet},
                {"checkerboard_camera", Kind::Fx}};
  for (const auto &s : scenes) {
    SCOPED_TRACE(s.scene);
    ASSERT_TRUE(document.open(project() + "scenes" +
                              TFilePath(std::string(s.scene) + ".tnz")));
    int column = 0;
    while (column < line->columnCount() && line->layer(column).kind != s.kind)
      ++column;
    ASSERT_LT(column, line->columnCount());
    EXPECT_FALSE(line->layer(column).name.empty());
    const std::vector<ShellTimelineSpan> all = line->spans(column, 0, 1000);
    ASSERT_FALSE(all.empty());
    if (s.kind != Kind::Subsheet) EXPECT_EQ(all.size(), 1u);

    const int row = all[0].from, count = undos();
    select(row, column, row, column);
    EXPECT_FALSE(line->copy().error.empty());
    EXPECT_FALSE(line->cut().error.empty());
    EXPECT_FALSE(line->remove().error.empty());
    EXPECT_FALSE(line->insertEmpty().error.empty());
    EXPECT_FALSE(line->duplicate().error.empty());
    EXPECT_FALSE(line->addBlank().error.empty());
    EXPECT_FALSE(line->hold(2).error.empty());
    EXPECT_FALSE(line->press(Grip::Block, row, column));
    EXPECT_FALSE(line->press(Grip::End, row, column));
    EXPECT_FALSE(line->isDragging());
    EXPECT_EQ(undos(), count);
  }
}

TEST_F(ShellTimelineTest, NothingIsMovedIntoThose) {
  ASSERT_TRUE(document.open(project() + "scenes/subxsheet.tnz"));
  int to = 0;
  while (line->layer(to).kind != Kind::Subsheet)
    ASSERT_LT(++to, line->columnCount());
  const int from = line->columnCount(), below = line->rowCount() + 5;
  put(from, "a1 a2");
  for (const auto &keys : {with(false, false, false), with(true, false, false),
                           with(false, false, true)}) {
    ASSERT_TRUE(line->press(Grip::Block, 0, from, keys));
    line->drag(below, to);
    ShellCells aim;
    bool isThere = true;
    ASSERT_TRUE(line->aim(aim, isThere));
    EXPECT_EQ(aim.c0, to);
    EXPECT_FALSE(isThere);
    line->release();
    EXPECT_EQ(cells(from), "a1 a2");
    EXPECT_TRUE(xsheet()->getCell(below, to).isEmpty());
    TSelection::setCurrent(nullptr);
  }
}

TEST_F(ShellTimelineTest, EyeAndLockAreNotInTheHistory) {
  put(0, "a1");
  const int count = undos();
  app.getCurrentScene()->setDirtyFlag(false);
  EXPECT_TRUE(line->setVisible(0, false));
  EXPECT_FALSE(line->layer(0).isVisible);
  EXPECT_TRUE(xsheet()->getColumn(0)->isPreviewVisible());
  EXPECT_TRUE(wasTold(Change::Cells));
  EXPECT_TRUE(document.isModified());
  changes.clear();
  EXPECT_TRUE(line->setLocked(0, true));
  EXPECT_TRUE(line->layer(0).isLocked);
  EXPECT_TRUE(wasTold(Change::Cells));
  EXPECT_EQ(undos(), count);

  Preferences::instance()->setValue(unifyColumnVisibilityToggles, true);
  EXPECT_TRUE(line->setVisible(0, true));
  EXPECT_TRUE(line->setVisible(0, false));
  EXPECT_FALSE(xsheet()->getColumn(0)->isPreviewVisible());
  Preferences::instance()->setValue(unifyColumnVisibilityToggles, false);
}

//-----------------------------------------------------------------------------
// What is selected

TEST_F(ShellTimelineTest, AClickGoesThereAndSelects) {
  put(0, "a1 a2 a3");
  put(1, "b1 b2 b3");
  ASSERT_TRUE(line->press(Grip::Cell, 2, 1));
  line->release();
  EXPECT_EQ(line->currentRow(), 2);
  EXPECT_EQ(line->currentColumn(), 1);
  EXPECT_EQ(selected(), "2,1-2,1");
  EXPECT_TRUE(wasTold(Change::Current));
  EXPECT_TRUE(wasTold(Change::Selection));

  // backwards, and out of the sheet
  ASSERT_TRUE(line->press(Grip::Cell, 2, 1));
  line->drag(-5, 0);
  EXPECT_EQ(selected(), "0,0-2,1");
  line->drag(1, -3);  // no such column: as it was
  EXPECT_EQ(selected(), "0,0-2,1");
  line->release();
  EXPECT_EQ(line->currentRow(), 2);

  // with shift the nearer edge comes
  ASSERT_TRUE(line->press(Grip::Cell, 5, 1, with(true, false, false)));
  EXPECT_EQ(selected(), "0,0-5,1");
  line->drag(1, 1);
  EXPECT_EQ(selected(), "0,0-1,1");
  line->release();
  EXPECT_FALSE(line->press(Grip::Cell, 0, -1));
  EXPECT_FALSE(line->press(Grip::Cell, -1, 0));
}

TEST_F(ShellTimelineTest, SomethingElseIsSelected) {
  put(0, "a1 a2 a3");
  select(0, 0, 2, 0);
  TSelection::setCurrent(nullptr);
  EXPECT_EQ(selected(), "none");
  EXPECT_FALSE(line->remove());
  EXPECT_EQ(cells(0), "a1 a2 a3");
}

// as the selection tool, when it gets a drawing on the way there
TEST_F(ShellTimelineTest, SomebodySelectsOnTheWay) {
  put(0, "a1 a2 a3");
  put(1, "b1 b2 b3");
  const auto other = [] { TSelection::setCurrent(nullptr); };
  const int column = app.getCurrentColumn()->addListener(
      [&](TColumnHandleCore::Event) { other(); });
  const int frame = app.getCurrentFrame()->addListener(
      [&](TFrameHandleCore::Event) { other(); });

  ASSERT_TRUE(line->press(Grip::Cell, 1, 1));
  EXPECT_EQ(selected(), "1,1-1,1");
  EXPECT_FALSE(app.areCellsDragged());
  line->drag(2, 1);  // still held
  EXPECT_EQ(selected(), "1,1-2,1");
  line->release();
  EXPECT_FALSE(app.areCellsDragged());

  app.getCurrentFrame()->setFrame(6);
  app.getCellSelection()->makeCurrent();
  app.getCellSelection()->select(1, 1, 2, 1);
  ASSERT_TRUE(line->press(Grip::End, 3, 1));
  line->drag(5, 1);
  EXPECT_EQ(selected(), "1,1-4,1");
  EXPECT_TRUE(app.areCellsDragged());
  line->release();
  EXPECT_FALSE(app.areCellsDragged());
  EXPECT_EQ(undos(), 1);

  ASSERT_TRUE(line->remove());
  ASSERT_TRUE(document.undo());
  app.getCurrentColumn()->removeListener(column);
  app.getCurrentFrame()->removeListener(frame);
}

//-----------------------------------------------------------------------------
// The commands

TEST_F(ShellTimelineTest, NothingSelectedNothingDone) {
  put(0, "a1 a2 a3");
  const int count = undos();
  for (const TCmdResult &r :
       {line->copy(), line->cut(), line->paste(), line->remove(),
        line->insertEmpty(), line->duplicate(), line->addBlank(), line->hold(2),
        line->holdLonger(), line->holdShorter()}) {
    EXPECT_FALSE(r);
    EXPECT_TRUE(r.error.empty());
  }
  EXPECT_FALSE(line->press(Grip::End, 0, 0));
  EXPECT_TRUE(line->press(Grip::Block, 7, 0));  // there is no handle
  line->release();
  EXPECT_EQ(selected(), "7,0-7,0");
  EXPECT_EQ(undos(), count);
}

TEST_F(ShellTimelineTest, CutAndPaste) {
  put(0, "a1 a2 a3 a4");
  select(0, 0, 0, 0);
  EXPECT_FALSE(line->paste().error.empty());  // nothing there

  select(1, 0, 2, 0);
  EXPECT_TRUE(line->cut());
  EXPECT_EQ(cells(0), "a1 a4");
  select(0, 0, 0, 0);
  EXPECT_TRUE(line->paste());
  EXPECT_EQ(cells(0), "a2 a3 a1 a4");
  EXPECT_EQ(selected(), "0,0-1,0");
  EXPECT_TRUE(document.undo());
  EXPECT_TRUE(document.undo());
  EXPECT_EQ(cells(0), "a1 a2 a3 a4");
  EXPECT_TRUE(document.redo());
  EXPECT_TRUE(document.redo());
  EXPECT_EQ(cells(0), "a2 a3 a1 a4");
}

TEST_F(ShellTimelineTest, WhatWasCopiedGoesWithItsScene) {
  put(0, "a1 a2");
  select(0, 0, 1, 0);
  EXPECT_TRUE(line->copy());
  ASSERT_TRUE(document.newScene());
  select(0, 0, 0, 0);
  EXPECT_FALSE(line->paste());
  EXPECT_EQ(cells(0), "");
}

// Of several columns the topmost is the one that is selected
TEST_F(ShellTimelineTest, PastingInAHorizontalOne) {
  put(0, "a1");
  put(1, "b1");
  select(0, 0, 0, 1);
  EXPECT_TRUE(line->copy());
  line->setHorizontal(true);
  select(0, 3, 0, 3);
  EXPECT_TRUE(line->paste());
  EXPECT_EQ(cells(2), "a1");
  EXPECT_EQ(cells(3), "b1");
  select(0, 0, 0, 0);
  EXPECT_FALSE(line->paste());  // there is none below
}

TEST_F(ShellTimelineTest, RemoveInsertAndHold) {
  put(0, "a1 a2 a3 a4");
  select(1, 0, 1, 0);
  EXPECT_TRUE(line->remove());
  EXPECT_EQ(cells(0), "a1 - a3 a4");
  EXPECT_TRUE(document.undo());
  EXPECT_TRUE(line->insertEmpty());
  EXPECT_EQ(cells(0), "a1 - a2 a3 a4");
  EXPECT_TRUE(document.undo());

  select(0, 0, 3, 0);
  EXPECT_TRUE(line->hold(2));
  EXPECT_EQ(cells(0), "a1 a1 a2 a2 a3 a3 a4 a4");
  EXPECT_TRUE(document.undo());
  EXPECT_FALSE(line->hold(0));
  EXPECT_TRUE(line->holdLonger());
  EXPECT_EQ(cells(0), "a1 a1 a2 a2 a3 a3 a4 a4");
  EXPECT_EQ(selected(), "0,0-7,0");
  EXPECT_TRUE(line->holdShorter());
  EXPECT_EQ(cells(0), "a1 a2 a3 a4");
  EXPECT_EQ(selected(), "0,0-3,0");
}

TEST_F(ShellTimelineTest, AnotherDrawing) {
  put(0, "a1 a2");
  app.getCurrentTool()->setTool(T_Brush);
  select(1, 0, 1, 0);
  EXPECT_TRUE(line->duplicate());
  EXPECT_EQ(line->rowCount(), 3);
  EXPECT_EQ(line->currentRow(), 2);  // on the new one
  EXPECT_TRUE(document.undo());
  EXPECT_EQ(cells(0), "a1 a2");
  select(3, 0, 3, 0);
  EXPECT_TRUE(line->addBlank());
  EXPECT_FALSE(xsheet()->getCell(3, 0).isEmpty());
  EXPECT_TRUE(document.undo());
  EXPECT_EQ(cells(0), "a1 a2");

  line->setLocked(0, true);
  select(1, 0, 1, 0);
  EXPECT_FALSE(line->duplicate().error.empty());
}

//-----------------------------------------------------------------------------
// Dragging cells

TEST_F(ShellTimelineTest, TheEndIsDragged) {
  put(0, "a1 a1 a2");
  select(0, 0, 1, 0);
  const int count = undos();
  ASSERT_TRUE(line->press(Grip::End, 2, 0));
  EXPECT_TRUE(line->isDragging());
  for (int r = 3; r <= 5; ++r) line->drag(r, 0);
  EXPECT_EQ(cells(0), "a1 a1 a1 a1 a1 a2");
  EXPECT_TRUE(wasTold(Change::Cells));
  // nothing is undone in the middle of it
  EXPECT_FALSE(document.undo());
  line->release();
  EXPECT_FALSE(line->isDragging());
  EXPECT_EQ(undos(), count + 1);
  EXPECT_EQ(selected(), "0,0-4,0");
  EXPECT_TRUE(document.undo());
  EXPECT_EQ(cells(0), "a1 a1 a2");
  EXPECT_EQ(selected(), "0,0-1,0");
}

TEST_F(ShellTimelineTest, ABlockIsMoved) {
  put(0, "a1 a2 a3 - b1");
  for (bool isHorizontal : {false, true}) {
    SCOPED_TRACE(isHorizontal);
    line->setHorizontal(isHorizontal);
    TSelection::setCurrent(nullptr);
    // what is there: the level
    ASSERT_TRUE(line->press(Grip::Block, 1, 0));
    EXPECT_EQ(selected(), "0,0-2,0");
    ShellCells aim;
    bool isThere = false;
    line->drag(8, 0);
    ASSERT_TRUE(line->aim(aim, isThere));
    EXPECT_EQ(aim.r0, 7);
    EXPECT_TRUE(isThere);
    EXPECT_FALSE(document.undo());
    line->release();
    EXPECT_FALSE(line->aim(aim, isThere));
    EXPECT_EQ(cells(0), "- - - - b1 - - a1 a2 a3");
    EXPECT_EQ(selected(), "7,0-9,0");
    EXPECT_TRUE(document.undo());
    EXPECT_EQ(cells(0), "a1 a2 a3 - b1");
  }
}

// The scene is closed, or strokes are selected, with the button still down
TEST_F(ShellTimelineTest, ABlockThatFindsNoRoomStaysSelected) {
  put(0, "a1 - - b1 b2");
  select(0, 0, 0, 0);
  const int count = undos();
  ASSERT_TRUE(line->press(Grip::Block, 0, 0));
  line->drag(3, 0);
  line->release();
  EXPECT_EQ(cells(0), "a1 - - b1 b2");
  EXPECT_EQ(selected(), "0,0-0,0");
  EXPECT_EQ(undos(), count);

  // where it was last
  ASSERT_TRUE(line->press(Grip::Block, 0, 0));
  line->drag(2, 0);
  line->drag(3, 0);
  line->release();
  EXPECT_EQ(cells(0), "- - a1 b1 b2");
  EXPECT_EQ(selected(), "2,0-2,0");
  EXPECT_EQ(undos(), count + 1);
}

TEST_F(ShellTimelineTest, ADragThatIsCutShort) {
  line->setHorizontal(true);
  put(0, "a1 a2 a3");
  ASSERT_TRUE(line->press(Grip::Block, 1, 0));
  line->drag(5, 0);
  TSelection::setCurrent(nullptr);
  EXPECT_FALSE(line->isDragging());
  line->drag(9, 0);
  line->release();
  EXPECT_EQ(cells(0), "- - - - a1 a2 a3");
  EXPECT_TRUE(document.undo());
  EXPECT_EQ(cells(0), "a1 a2 a3");

  ASSERT_TRUE(line->press(Grip::Block, 1, 0));
  line->drag(5, 0);
  ASSERT_TRUE(document.newScene());
  EXPECT_FALSE(line->isDragging());
  EXPECT_FALSE(document.undo());
  app.getCurrentTool()->setTool(T_Brush);
  drawLine();
  EXPECT_TRUE(document.undo());
}

//-----------------------------------------------------------------------------

// Anything in any order: what is shown is what is in the sheet, and the
// history leads back to where it began and forth again.
TEST_F(ShellTimelineTest, AnythingInAnyOrder) {
  for (unsigned seed = 1; seed <= 12; ++seed) {
    SCOPED_TRACE(seed);
    ASSERT_TRUE(document.newScene());
    TUndoManager::manager()->reset();
    std::mt19937 random(seed);
    const auto any = [&](int n) { return int(random() % n); };
    put(0, "a1 a1 a2 a3 - a4 a4");
    put(1, "b1 b2 b3 b4 b5");
    put(2, "- - c1 c2");
    line->setHorizontal(seed % 2);
    app.getCurrentTool()->setTool(T_Brush);

    const auto all = [&] {
      std::string s;
      for (int c = 0; c < 8; ++c) s += cells(c) + "|";
      return s;
    };
    const std::string before = all();
    for (int i = 0; i < 60; ++i) {
      const int r = any(10), c = any(4);
      switch (any(15)) {
      case 0:
        line->cut();
        break;
      case 1:
        line->copy();
        break;
      case 2:
        line->paste();
        break;
      case 3:
        line->remove();
        break;
      case 4:
        line->insertEmpty();
        break;
      case 5:
        line->duplicate();
        break;
      case 6:
        line->addBlank();
        break;
      case 7:
        line->hold(1 + any(3));
        break;
      case 8:
        any(2) ? line->holdLonger() : line->holdShorter();
        break;
      case 9:
        any(2) ? document.undo() : document.redo();
        break;
      case 10:
      case 11: {
        const Grip grip = any(2)   ? Grip::Block
                          : any(3) ? Grip::End
                                   : Grip::Start;
        const auto keys = with(any(3) == 0, any(3) == 0, any(3) == 0);
        if (line->press(grip, r, c, keys))
          for (int k = any(5); k >= 0; --k) line->drag(any(12), any(4));
        if (any(8)) line->release();
        break;
      }
      default:
        line->press(Grip::Cell, r, c, with(any(4) == 0, false, false));
        line->drag(any(10), any(4));
        line->release();
      }
      // what is shown
      const int from = any(4), to = from + any(12);
      for (int k = 0; k < line->columnCount(); ++k) {
        int next = from;
        for (const ShellTimelineSpan &span : line->spans(k, from, to)) {
          for (; next < span.from; ++next)
            ASSERT_TRUE(xsheet()->getCell(next, k).isEmpty());
          for (; next <= span.to; ++next)
            ASSERT_EQ(xsheet()->getCell(next, k), span.cell);
          ASSERT_EQ(span.isBegun,
                    span.from > 0 &&
                        xsheet()->getCell(span.from - 1, k) == span.cell);
          ASSERT_EQ(span.isGoingOn,
                    xsheet()->getCell(span.to + 1, k) == span.cell);
        }
        for (; next <= to; ++next)
          ASSERT_TRUE(xsheet()->getCell(next, k).isEmpty());
      }
      ASSERT_TRUE(line->selection().isEmpty() || line->selection().c0 >= 0);
    }
    line->release();
    while (document.redo());
    const std::string after = all();
    while (document.undo());
    EXPECT_EQ(all(), before);
    while (document.redo());
    EXPECT_EQ(all(), after);
  }
}
