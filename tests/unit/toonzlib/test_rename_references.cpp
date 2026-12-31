// The names in an expression, when what they name has another one (known
// issue 239)

#include "toonz/txsheetexpr.h"

#include <gtest/gtest.h>

namespace {

TStageObjectId col(int i) { return TStageObjectId::ColumnId(i - 1); }

std::string renamed(const std::string &text) {
  ExpressionNames names;
  names.objects = {{col(1), col(3)},
                   {col(2), col(1)},
                   {col(3), col(2)},
                   {col(10), col(11)},
                   {TStageObjectId::CameraId(0), TStageObjectId::CameraId(1)},
                   {TStageObjectId::PegbarId(1), TStageObjectId::PegbarId(0)}};
  names.fxs     = {{"blur1", "blur2"}, {"col1", "glow7"}};
  return renameReferences(text, names);
}

}  // namespace

TEST(RenameReferences, InEachWayANameIsWritten) {
  EXPECT_EQ("col3.y+1", renamed("col1.y+1"));
  EXPECT_EQ("Col3.y + COL1.X", renamed("Col1.y + COL2.X"));
  EXPECT_EQ("col3 .y+ col3 . x", renamed("col1 .y+ col1 . x"));
  EXPECT_EQ("col3.y*col1.y", renamed("col01.y*col002.y"));
  EXPECT_EQ("col3.cell+col1.y(frame - 1)",
            renamed("col1.cell+col2.y(frame - 1)"));
  EXPECT_EQ("cam2.x+Camera2.x", renamed("cam1.x+Camera1.x"));
  EXPECT_EQ("peg1.x-pegbar1.x", renamed("peg2.x-pegbar2.x"));
  EXPECT_EQ("fx.blur2.value+FX . blur2.value",
            renamed("fx.blur1.value+FX . Blur1.value"));
}

TEST(RenameReferences, NothingElse) {
  for (const char *text :
       {"", "3", "col4.y", "tab.x+table.y", "frame/2.5+1e3", "sin(t)*col1",
        "mycol1.y", "col1y.y", "fx.blur3.value", "peg3.x", "  col 1.y ", "col1",
        "col0.y", "col1.5", "?"})
    EXPECT_EQ(text, renamed(text));
  // the name of an effect may be that of a column, and the other way round
  EXPECT_EQ("fx.glow7.value+col3.y", renamed("fx.col1.value+col1.y"));
  EXPECT_EQ("fx.other.col1.y", renamed("fx.other.col1.y"));
  EXPECT_EQ("col1.y", renameReferences("col1.y", ExpressionNames()));
}

// As when a sub-xsheet is exploded: its table becomes a pegbar
TEST(RenameReferences, AnotherKindOfObject) {
  ExpressionNames names;
  names.objects = {{TStageObjectId::TableId, TStageObjectId::PegbarId(2)},
                   {TStageObjectId::PegbarId(0), TStageObjectId::TableId}};
  EXPECT_EQ("peg3.x+pegbar3.y", renameReferences("table.x+tab.y", names));
  EXPECT_EQ("table.x+tab.y", renameReferences("peg1.x+pegbar1.y", names));
}
