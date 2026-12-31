// What a shell does to whole layers (core/shell, ShellLayers): new ones,
// deleting, names, their order, and the undo of it. That it leaves the same
// as in the Qt application is checked by tools/appdrive/native.py.

#include "shell_test_env.h"

#include "shell/shellcommands.h"
#include "shell/shelllayers.h"
#include "shell/shelltimeline.h"

#include "toonz/levelset.h"
#include "toonz/tcamera.h"
#include "toonz/toonzscene.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txshcell.h"
#include "toonz/txshcolumn.h"
#include "toonz/txshsimplelevel.h"

#include "tconvert.h"
#include "tdoublekeyframe.h"
#include "tdoubleparam.h"
#include "tsystem.h"
#include "tundo.h"
#include "tvectorimage.h"

#include "texpression.h"
#include "toonz/txsheetexpr.h"

#include <map>
#include <random>

using namespace shell_test;

namespace {

class ShellLayersTest : public ShellTest {
public:
  ShellTimeline line{app, nullptr};
  ShellLayers layers{app};
  std::vector<std::wstring> questions;
  bool answer = true;

  void SetUp() override {
    ShellTest::SetUp();
    asked.answer = DocumentHost::Answer::DontSave;
    app.setAsker([this](const std::wstring &question) {
      questions.push_back(question);
      return answer;
    });
  }
  void TearDown() override {
    layers.release();
    app.setAsker(nullptr);
    ShellTest::TearDown();
  }

  // a drawing in the first frame of each: a level for each letter
  void put(const std::string &names) {
    for (int c = 0; c < int(names.size()); ++c) {
      if (names[c] == '-') continue;
      TXshSimpleLevel *level =
          app.getCurrentScene()
              ->getScene()
              ->createNewLevel(PLI_XSHLEVEL, std::wstring(1, names[c]))
              ->getSimpleLevel();
      level->setFrame(TFrameId(1), new TVectorImage);
      xsheet()->setCell(0, c, TXshCell(level, TFrameId(1)));
    }
    xsheet()->updateFrameCount();
    app.getCurrentXsheet()->notifyXsheetChanged();
  }
  std::string order() const {
    std::string s;
    for (int c = 0; c < xsheet()->getColumnCount(); ++c) {
      const TXshCell cell = xsheet()->getCell(0, c);
      s += cell.isEmpty() ? "-" : ::to_string(cell.m_level->getName());
    }
    return s;
  }
  std::string selected() const {
    std::string s;
    for (int c : layers.selection()) s += std::to_string(c);
    return s;
  }
  bool press(int column, bool shift = false, bool command = false) {
    ShellLayers::Keys keys;
    keys.shift = shift, keys.command = command;
    return layers.press(column, keys);
  }
  void click(int column, bool shift = false, bool command = false) {
    ASSERT_TRUE(press(column, shift, command));
    layers.release();
  }
  TStageObject *object(int column) const {
    return xsheet()->getStageObject(TStageObjectId::ColumnId(column));
  }
  void express(int column, const std::string &text) {
    TDoubleKeyframe key;
    key.m_frame          = 0;
    key.m_type           = TDoubleKeyframe::Expression;
    key.m_expressionText = text;
    object(column)->getParam(TStageObject::T_Y)->setKeyframe(key);
  }
  int undos() const { return TUndoManager::manager()->getHistoryCount(); }
};

}  // namespace

//-----------------------------------------------------------------------------
// The pointer

TEST_F(ShellLayersTest, AClickSelectsAndMakesItCurrent) {
  put("abcde");
  const int before = undos();
  click(2);
  EXPECT_EQ("2", selected());
  EXPECT_EQ(2, line.currentColumn());
  EXPECT_EQ(TStageObjectId::ColumnId(2), app.getCurrentObject()->getObjectId());
  click(4, false, true);
  EXPECT_EQ("24", selected());
  // on one that is selected the others stay, to be dragged with it
  ASSERT_TRUE(press(2));
  EXPECT_EQ("24", selected());
  layers.drag(3), layers.drag(2);
  layers.release();
  EXPECT_EQ("24", selected());
  click(0, true);
  EXPECT_EQ("0124", selected());
  click(1, false, true);
  EXPECT_EQ("024", selected());
  click(2, true);
  EXPECT_EQ("024", selected());
  // until it is let go where it was
  click(2);
  EXPECT_EQ("2", selected());
  click(2, false, true);
  EXPECT_EQ("2", selected());
  click(3);
  EXPECT_EQ("3", selected());
  click(1, true);
  EXPECT_EQ("123", selected());
  EXPECT_EQ("abcde", order());
  EXPECT_EQ(before, undos());
  EXPECT_FALSE(app.areCellsDragged());

  // cells instead
  ASSERT_TRUE(line.press(ShellTimeline::Grip::Cell, 0, 1));
  line.release();
  EXPECT_EQ("", selected());
  // and an empty one
  click(7);
  EXPECT_EQ("7", selected());
  EXPECT_TRUE(line.selection().isEmpty());
  EXPECT_FALSE(press(-1));
}

TEST_F(ShellLayersTest, IsDraggedAndUndoneInOneStep) {
  put("abcd");
  const int before = undos();
  ASSERT_TRUE(press(0));
  EXPECT_TRUE(app.areCellsDragged());
  layers.drag(1);
  EXPECT_EQ("bacd", order());  // at once
  layers.drag(3);
  EXPECT_EQ("bcda", order());
  layers.drag(9);  // no farther: there would be an empty one
  EXPECT_EQ("bcda", order());
  layers.drag(2);
  EXPECT_EQ("bcad", order());
  EXPECT_EQ(2, line.currentColumn());
  EXPECT_EQ("2", selected());
  layers.release();
  EXPECT_FALSE(app.areCellsDragged());
  EXPECT_EQ(before + 1, undos());
  ASSERT_TRUE(document.undo());
  EXPECT_EQ("abcd", order());
  EXPECT_EQ("0", selected());
  ASSERT_TRUE(document.redo());
  EXPECT_EQ("bcad", order());
  EXPECT_EQ("2", selected());

  // there and back is nothing
  ASSERT_TRUE(press(1));
  layers.drag(-5);
  EXPECT_EQ("cbad", order());
  layers.drag(1);
  layers.release();
  EXPECT_EQ("bcad", order());
  EXPECT_EQ(before + 1, undos());
}

TEST_F(ShellLayersTest, SeveralAreDraggedByAnyOfThem) {
  put("abcdef");
  click(1);
  click(3, false, true);
  ASSERT_TRUE(press(3));
  layers.drag(4);
  EXPECT_EQ("acbedf", order());
  layers.drag(5);
  EXPECT_EQ("acebfd", order());
  layers.drag(0);  // the lower one is at the bottom
  EXPECT_EQ("02", selected());
  EXPECT_EQ("badcef", order());
  layers.release();
  ASSERT_TRUE(document.undo());
  EXPECT_EQ("abcdef", order());
  EXPECT_EQ("13", selected());
}

TEST_F(ShellLayersTest, DoesNotGoOnWhenSomethingElseIsSelected) {
  put("abc");
  ASSERT_TRUE(press(0));
  layers.drag(1);
  app.getColumnSelection()->selectNone();
  layers.drag(2);
  EXPECT_FALSE(layers.isDragging());
  EXPECT_FALSE(app.areCellsDragged());
  ASSERT_TRUE(press(0));
  ASSERT_TRUE(document.newScene());
  layers.drag(2);
  layers.release();
  EXPECT_FALSE(app.areCellsDragged());
}

// Whatever is dragged where: what undo and redo leave is what was there
TEST_F(ShellLayersTest, AtRandom) {
  put("abcdefg");
  std::mt19937 random(7);
  std::vector<std::string> states = {order()};
  const int before                = undos();
  for (int i = 0; i < 200; ++i) {
    ASSERT_TRUE(press(random() % 7, random() % 4 == 0, random() % 3 == 0));
    for (int n = random() % 4; n > 0; --n) {
      layers.drag(int(random() % 11) - 2);
      const std::string now = order();
      ASSERT_EQ(7u, now.size());
      ASSERT_EQ(std::string::npos, now.find('-'));
    }
    layers.release();
    if (int(states.size()) <= undos() - before) states.push_back(order());
    ASSERT_EQ(states.back(), order());
  }
  ASSERT_GT(states.size(), 20u);
  for (size_t i = states.size() - 1; i > 0; --i) {
    ASSERT_TRUE(document.undo());
    ASSERT_EQ(states[i - 1], order());
  }
  for (size_t i = 1; i < states.size(); ++i) {
    ASSERT_TRUE(document.redo());
    ASSERT_EQ(states[i], order());
  }
}

//-----------------------------------------------------------------------------
// New ones

TEST_F(ShellLayersTest, ANewOneIsAboveTheCurrentOne) {
  put("xyz");
  click(1);
  ASSERT_TRUE(layers.add(PLI_XSHLEVEL));
  EXPECT_EQ("xyAz", order());
  EXPECT_EQ(2, line.currentColumn());
  EXPECT_EQ("A", ::to_string(app.getCurrentLevel()->getLevel()->getName()));
  EXPECT_EQ(TImage::VECTOR, app.currentImageType());
  // where nothing is it is put there
  line.setCurrentRow(3);
  ASSERT_TRUE(layers.add(PLI_XSHLEVEL));
  EXPECT_EQ("xyAz", order());
  EXPECT_EQ("B", ::to_string(xsheet()->getCell(3, 2).m_level->getName()));
  ASSERT_TRUE(document.undo());
  EXPECT_TRUE(xsheet()->getCell(3, 2).isEmpty());
  ASSERT_TRUE(document.undo());
  EXPECT_EQ("xyz", order());
  ASSERT_TRUE(document.redo());
  EXPECT_EQ("xyAz", order());
}

TEST_F(ShellLayersTest, RasterOnesHaveTheCamerasSizeAndAFile) {
  const TFilePath folder = scratch() + "layers";
  TSystem::mkDir(folder);
  ASSERT_TRUE(document.saveAs(folder + TFilePath("layers.tnz")));
  Preferences::instance()->setValue(newLevelSizeToCameraSizeEnabled, true);
  const TCamera *camera = app.getCurrentScene()->getScene()->getCurrentCamera();
  int type              = 0;
  for (int t : {TZP_XSHLEVEL, OVL_XSHLEVEL}) {
    ASSERT_TRUE(layers.add(t));
    TXshSimpleLevel *level =
        xsheet()->getCell(0, line.currentColumn()).getSimpleLevel();
    ASSERT_TRUE(level);
    EXPECT_EQ(t, level->getType());
    EXPECT_EQ(camera->getRes(), level->getResolution());
    const TFilePath file =
        app.getCurrentScene()->getScene()->decodeFilePath(level->getPath());
    EXPECT_TRUE(TSystem::doesExistFileOrLevel(file)) << file;
    EXPECT_EQ(type++, line.currentColumn());
  }
  Preferences::instance()->setValue(newLevelSizeToCameraSizeEnabled, false);
}

TEST_F(ShellLayersTest, ANameThatIsTakenIsLeftOut) {
  put("ABD");
  click(0);
  ASSERT_TRUE(layers.add(PLI_XSHLEVEL));
  EXPECT_EQ("ACBD", order());
  ASSERT_TRUE(layers.add(PLI_XSHLEVEL));
  EXPECT_EQ("ACEBD", order());
}

//-----------------------------------------------------------------------------
// Deleting

TEST_F(ShellLayersTest, AreDeletedAndBack) {
  put("abcd");
  click(1);
  click(3, false, true);
  ASSERT_TRUE(layers.remove());
  EXPECT_EQ("ac", order());
  EXPECT_EQ("", selected());
  EXPECT_TRUE(questions.empty());
  ASSERT_TRUE(document.undo());
  EXPECT_EQ("abcd", order());
  ASSERT_TRUE(document.redo());
  EXPECT_EQ("ac", order());
  // nothing is selected, and nothing is there
  EXPECT_FALSE(layers.remove());
  click(6);
  const int before = undos();
  EXPECT_FALSE(layers.remove());
  EXPECT_EQ(before, undos());
}

TEST_F(ShellLayersTest, AsksIfAnExpressionNamesIt) {
  put("abcd");
  express(1, "col1.y + 1");
  object(3);  // (until it has one its name means nothing)
  express(2, "col4.y");
  object(1)->setName("hand");
  answer = false;
  click(0);
  // told not to: nothing has changed
  const int before = undos();
  app.getCurrentScene()->setDirtyFlag(false);
  EXPECT_FALSE(layers.remove());
  EXPECT_EQ("abcd", order());
  EXPECT_EQ(before, undos());
  EXPECT_FALSE(app.getCurrentScene()->getDirtyFlag());
  EXPECT_EQ(
      "col1.y + 1",
      object(1)->getParam(TStageObject::T_Y)->getKeyframe(0).m_expressionText);
  EXPECT_EQ("0", selected());
  ASSERT_EQ(1u, questions.size());
  EXPECT_NE(std::wstring::npos, questions[0].find(L"\n  hand (2) "))
      << ::to_string(questions[0]);
  // and one that would name another
  EXPECT_NE(std::wstring::npos, questions[0].find(L"\n  Col3 "));

  // what names it is deleted too, and there is nothing after them
  express(2, "0");
  click(1, false, true);
  ASSERT_TRUE(layers.remove());
  EXPECT_EQ("cd", order());
  EXPECT_EQ(1u, questions.size());
  ASSERT_TRUE(document.undo());
  express(2, "col4.y");

  answer = true;
  click(3);
  ASSERT_TRUE(layers.remove());
  ASSERT_EQ(2u, questions.size());
  EXPECT_NE(std::wstring::npos, questions[1].find(L"\n  Col3 "));
  EXPECT_EQ("abc", order());
}

// There are expressions, but none names it
TEST_F(ShellLayersTest, DoesNotAskIfNoExpressionNamesIt) {
  put("abcd");
  express(1, "col1.y + 1");
  express(2, "frame * 2");
  answer = false;
  for (int column : {3, 2, 1}) {
    click(column);
    ASSERT_TRUE(layers.remove()) << column;
  }
  EXPECT_EQ("a", order());
  EXPECT_TRUE(questions.empty());
}

// What an expression says is a column's number: it stays as it is, and is
// another layer's once it is read again (known issue 219)
TEST_F(ShellLayersTest, ExpressionsDoNotFollowALayer) {
  put("abcd");
  const auto y = [&](int column) {
    return object(column)->getParam(TStageObject::T_Y);
  };
  y(0)->setDefaultValue(7);
  y(1)->setDefaultValue(3);
  TDoubleKeyframe end;
  end.m_frame = 10;
  y(3)->setKeyframe(end);  // (one alone would be a number)
  express(3, "col1.y");
  EXPECT_NEAR(7, y(3)->getValue(0), 1e-6);
  ASSERT_TRUE(press(0));
  layers.drag(2);
  layers.release();
  ASSERT_EQ("bcad", order());
  EXPECT_EQ("col1.y", y(3)->getKeyframe(0).m_expressionText);
  // (what it had found is kept until then)
  EXPECT_NEAR(7, y(3)->getValue(0), 1e-6);
  express(3, "col1.y");
  EXPECT_NEAR(3, y(3)->getValue(0), 1e-6);
}

// Dragged, or shifted by another one: told not to, nothing has changed
TEST_F(ShellLayersTest, AsksIfAnExpressionNamesOneThatMoves) {
  put("abcd");
  object(2);  // (until it has one its name means nothing)
  express(0, "col3.y");
  object(0)->setName("hand");
  answer               = false;
  const int before     = undos();
  const auto unchanged = [&](const char *selection) {
    EXPECT_EQ("abcd", order());
    EXPECT_EQ(before, undos());
    EXPECT_EQ(selection, selected());
    EXPECT_FALSE(app.areCellsDragged());
    EXPECT_FALSE(app.getCurrentScene()->getDirtyFlag());
    ASSERT_EQ(1u, questions.size());
    EXPECT_NE(std::wstring::npos, questions[0].find(L"\n  hand (1) "))
        << ::to_string(questions[0]);
    questions.clear();
  };
  app.getCurrentScene()->setDirtyFlag(false);
  ASSERT_TRUE(press(1));
  layers.drag(3);
  EXPECT_EQ("acdb", order());
  EXPECT_TRUE(questions.empty());  // not while it is held
  layers.release();
  unchanged("1");
  EXPECT_EQ(1, line.currentColumn());
  EXPECT_FALSE(layers.add(PLI_XSHLEVEL));
  unchanged("1");
  EXPECT_FALSE(layers.remove());
  unchanged("1");

  // what it names stays where it is
  ASSERT_TRUE(press(3));
  layers.release();
  ASSERT_TRUE(layers.add(PLI_XSHLEVEL));
  ASSERT_TRUE(document.undo());
  ASSERT_TRUE(press(3));
  layers.release();
  ASSERT_TRUE(layers.remove());
  ASSERT_TRUE(document.undo());
  ASSERT_TRUE(press(0));
  layers.drag(1);
  layers.release();
  EXPECT_EQ("bacd", order());
  EXPECT_TRUE(questions.empty());
}

// Those that it asks about are those that are something else once the scene
// has been saved and opened again: no fewer, and no others
TEST_F(ShellLayersTest, AsksAboutWhatWouldBeWrongInTheFile) {
  const TFilePath folder = scratch() + "expressions";
  TSystem::mkDir(folder);
  std::mt19937 random(219);
  int asked = 0, wrong = 0, others = 0, rounds[3] = {0, 0, 0};
  for (int round = 0; round < 60; ++round) {
    SCOPED_TRACE(round);
    ASSERT_TRUE(document.newScene());
    questions.clear();
    put("abcdef");
    // half of them have numbers, that the others name
    std::vector<int> columns = {0, 1, 2, 3, 4, 5};
    std::shuffle(columns.begin(), columns.end(), random);
    for (int i = 0; i < 6; ++i) {
      TStageObject *o    = object(columns[i]);
      TDoubleParam *y    = o->getParam(TStageObject::T_Y);
      const bool isNamed = i < 3;
      o->setName("n" + std::to_string(i) + "n");
      if (isNamed) {
        y->setValue(0, 10 * (i + 1));
        continue;
      }
      TDoubleKeyframe end;
      end.m_frame = 10;
      y->setKeyframe(end);
      express(columns[i],
              "col" + std::to_string(columns[random() % 3] + 1) + ".y");
    }
    // whom each refers to, and its value
    const auto meanings = [&] {
      std::map<std::string, std::pair<std::string, double>> all;
      for (int c = 0; c < xsheet()->getColumnCount(); ++c) {
        if (!object(c)->hasSpecifiedName()) continue;
        TDoubleParam *y = object(c)->getParam(TStageObject::T_Y);
        auto &meaning   = all[object(c)->getName()];
        meaning.second  = y->getValue(0);
        if (!y->getKeyframeCount()) continue;
        TExpression expression;
        expression.setGrammar(y->getGrammar());
        expression.setOwnerParameter(y);
        expression.setText(y->getKeyframe(0).m_expressionText);
        std::set<int> numbers;
        std::set<TDoubleParam *> params;
        referenceParams(expression, numbers, params);
        meaning.first = "none";
        for (int n = 0; n < xsheet()->getColumnCount(); ++n)
          if (params.count(object(n)->getParam(TStageObject::T_Y)))
            meaning.first = object(n)->getName();
      }
      return all;
    };
    const auto before = meanings();
    ASSERT_EQ(6u, before.size());

    const int what = random() % 3, column = random() % 6;
    ++rounds[what];
    click(column);
    if (what == 0) {
      click((column + 2) % 6, false, true);
      ASSERT_TRUE(press(column));
      for (int n = 0; n < 3; ++n) layers.drag(random() % 6);
      layers.release();
    } else if (what == 1)
      ASSERT_TRUE(layers.add(PLI_XSHLEVEL));
    else
      ASSERT_TRUE(layers.remove());
    ASSERT_LE(questions.size(), 1u);

    const TFilePath file =
        folder + TFilePath("r" + std::to_string(round) + ".tnz");
    ASSERT_TRUE(document.saveAs(file));
    ASSERT_TRUE(document.newScene());
    ASSERT_TRUE(document.open(file));
    for (const auto &now : meanings()) {
      const auto &was      = before.at(now.first);
      const bool isWrong   = now.second.first != was.first;
      const bool isAnother = std::abs(now.second.second - was.second) > 1e-6;
      const bool isAsked =
          !questions.empty() &&
          questions[0].find(L"\n  " + ::to_wstring(now.first)) !=
              std::wstring::npos;
      EXPECT_EQ(isWrong, isAsked)
          << now.first << " was " << was.first << ", is " << now.second.first
          << ", did " << what << " with " << column << "\n"
          << (questions.empty() ? "" : ::to_string(questions[0]));
      if (!isAsked) EXPECT_FALSE(isAnother) << now.first;
      asked += isAsked, wrong += isWrong, others += isAnother;
    }
    // parameters that hold each other are never deleted
    for (int c = 0; c < xsheet()->getColumnCount(); ++c)
      if (object(c)->getParam(TStageObject::T_Y)->getKeyframeCount())
        express(c, "0");
  }
  EXPECT_GT(wrong, 40);
  EXPECT_EQ(asked, wrong);
  EXPECT_GT(others, 40);  // (not all: the other one may have the same value)
  for (int n : rounds) EXPECT_GT(n, 10);
}

// The timeline's cut takes away a column that nothing is left in
TEST_F(ShellLayersTest, AsksWhenItsLastCellsAreCut) {
  put("abc");
  express(1, "col1.y");
  answer = false;
  ASSERT_TRUE(line.press(ShellTimeline::Grip::Cell, 0, 0));
  line.release();
  line.cut();
  EXPECT_EQ("abc", order());
  EXPECT_EQ(1u, questions.size());
  // nobody there to be asked
  app.setAsker(nullptr);
  line.cut();
  EXPECT_EQ("abc", order());
  ShellTimeline::forgetCopiedCells();
}

//-----------------------------------------------------------------------------
// Names

TEST_F(ShellLayersTest, HasAnotherName) {
  put("ab");
  const std::wstring was = line.layer(0).name;
  ASSERT_TRUE(layers.rename(0, L"\u7ebf\u7a3f"));
  EXPECT_EQ(L"\u7ebf\u7a3f", line.layer(0).name);
  EXPECT_EQ("a", ::to_string(xsheet()->getCell(0, 0).m_level->getName()));
  EXPECT_TRUE(app.getCurrentScene()->getDirtyFlag());
  // it goes with it
  ASSERT_TRUE(press(0));
  layers.drag(1);
  layers.release();
  EXPECT_EQ(L"\u7ebf\u7a3f", line.layer(1).name);
  ASSERT_TRUE(document.undo());
  ASSERT_TRUE(document.undo());
  EXPECT_EQ(was, line.layer(0).name);
  ASSERT_TRUE(document.redo());
  EXPECT_EQ(L"\u7ebf\u7a3f", line.layer(0).name);
  // and has none of its own any more
  ASSERT_TRUE(layers.rename(0, L""));
  EXPECT_EQ(was, line.layer(0).name);
  const int before = undos();
  EXPECT_FALSE(layers.rename(0, L""));
  EXPECT_EQ(before, undos());
  EXPECT_FALSE(layers.canRename(2));
  EXPECT_FALSE(layers.rename(2, L"x"));
}

//-----------------------------------------------------------------------------
// The menus

TEST_F(ShellLayersTest, TheMenusDeleteWhatIsSelected) {
  put("abc");
  ShellCommands commands(app, line, layers);
  click(1);
  EXPECT_TRUE(commands.isEnabled("MI_Clear"));
  EXPECT_FALSE(commands.isEnabled("MI_Cut"));
  EXPECT_FALSE(commands.isEnabled("MI_Reframe2"));
  EXPECT_FALSE(commands.execute("MI_Cut"));
  ASSERT_TRUE(commands.execute("MI_Clear"));
  EXPECT_EQ("ac", order());
  EXPECT_FALSE(commands.isEnabled("MI_Clear"));
  // with nothing selected
  EXPECT_TRUE(commands.isEnabled("MI_NewVectorLevel"));
  ASSERT_TRUE(commands.execute("MI_NewVectorLevel"));
  EXPECT_EQ("acA", order());
}
