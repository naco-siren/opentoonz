// The type tool without Qt (core/tnztools/typetool.cpp), with the letters of
// fake_letters.h: what it places, where the cursor goes, the input method's
// text, the history.

#include "fake_letters.h"
#include "tools_test_env.h"

#include "../../../core/tnztools/typetool.h"
#include "../tnzcore/memory_key_value_store.h"

#include "tkeyvaluestore.h"
#include "tregion.h"
#include "tstroke.h"
#include "ttoonzimage.h"

#include "toonz/stage.h"

using namespace nexttoonz_test;
using namespace TypeToolText;

namespace {

// typetool.ini
MemoryKeyValueStore::Values &saved() {
  static MemoryKeyValueStore::Values values;
  return values;
}
std::wstring saved(const std::string &key) {
  return MemoryKeyValueStore::text(saved(), key);
}

std::unique_ptr<TKeyValueStore> openMemory(const TFilePath &) {
  return std::unique_ptr<TKeyValueStore>(new MemoryKeyValueStore(saved()));
}

//-----------------------------------------------------------------------------

class Services final : public TToolServices {
public:
  std::vector<std::wstring> warnings;
  void warn(const std::wstring &, const std::wstring &text) override {
    warnings.push_back(text);
  }
};

class TypeToolTest : public ToolsTest {
public:
  TKeyValueStore::Factory m_factory = nullptr;
  Services m_services;
  // on a vector level a size of 36 is 16
  const double m_scale = Stage::inch / Stage::standardDpi;

  void SetUp() override { m_factory = TKeyValueStore::setFactory(&openMemory); }
  void TearDown() override {
    if (m_tool) m_tool->onDeactivate();
    ToolsTest::TearDown();
    TKeyValueStore::setFactory(m_factory);
    saved().clear();
  }

  void start(TTool::ToolTargetType target = TTool::VectorImage) {
    FakeLetters::install();
    open(target == TTool::VectorImage ? "vector_basic" : "toonz_raster_basic");
    use(T_Type, target);
    set("Font:", L"Boxes");
    set("Style:", L"Regular");
    set("Size:", L"36");
  }

  void type(const std::wstring &text) {
    for (wchar_t c : text) {
      TKeyEvent e;
      e.m_text = std::wstring(1, c);
      m_tool->keyDown(e);
    }
  }
  void key(TKeyEvent::Key k) {
    TKeyEvent e;
    e.m_key = k;
    m_tool->keyDown(e);
  }

  // The strokes of the image from \p first on, as their boxes.
  std::vector<TRectD> boxes(int first) const {
    std::vector<TRectD> out;
    const TVectorImageP vi = image();
    for (int i = first; i < (int)vi->getStrokeCount(); ++i)
      out.push_back(vi->getStroke(i)->getBBox());
    return out;
  }
  int strokes() const { return TVectorImageP(image())->getStrokeCount(); }
};

}  // namespace

// (The tool is the process's and keeps the fonts it has found: first.)
TEST_F(TypeToolTest, WithoutLettersItDoesNothing) {
  if (TTextOutlines::service()) GTEST_SKIP() << "run it alone";
  open("vector_basic");
  use(T_Type, TTool::VectorImage);
  const int before = strokes();
  click(TPointD(0, 0));
  type(L"ab");
  key(TKeyEvent::Key_Escape);
  EXPECT_FALSE(m_tool->isActive());
  EXPECT_EQ(strokes(), before);
}

TEST_F(TypeToolTest, LettersAreStrokesWhereTheClickWas) {
  start();
  const int before = strokes();
  click(TPointD(-100, 50));
  EXPECT_TRUE(m_tool->isActive());
  type(L"Ho");
  key(TKeyEvent::Key_Return);
  type(L"x");
  EXPECT_EQ(strokes(), before) << "not yet";
  key(TKeyEvent::Key_Escape);

  // the font's size is a whole number
  const int size                = int(36 * m_scale);
  const std::vector<TRectD> box = boxes(before);
  ASSERT_EQ(box.size(), 4u) << "H, the two of o, x";
  EXPECT_NEAR(box[0].x0, -100, 1e-6);
  EXPECT_NEAR(box[0].y0, 50, 1e-6);
  EXPECT_NEAR(box[0].y1, 50 + size, 1e-6);
  EXPECT_NEAR(box[1].x0, -100 + size * 6 / 10, 1e-6);
  EXPECT_NEAR(box[1].y1, 50 + 0.5 * size, 1e-6);
  EXPECT_NEAR(box[3].x0, -100, 1e-6);
  EXPECT_NEAR(box[3].y0, 50 - (size + size / 5 + 2), 1e-6);

  // painted, but for the hole
  const TVectorImageP vi = image();
  const TRegion *o       = vi->getRegion(box[1].getP00() + TPointD(0.5, 0.5));
  ASSERT_TRUE(o);
  EXPECT_EQ(o->getStyle(), 1);
  const TRegion *hole =
      vi->getRegion(0.5 * (box[2].getP00() + box[2].getP11()));
  EXPECT_TRUE(!hole || hole->getStyle() == 0);

  TUndoManager::manager()->undo();
  EXPECT_EQ(strokes(), before);
  TUndoManager::manager()->redo();
  EXPECT_EQ(strokes(), before + 4);
}

TEST_F(TypeToolTest, LettersAreInkOnAToonzRasterLevel) {
  start(TTool::ToonzImage);
  const TToonzImageP ti  = image();
  const TRasterCM32P ras = ti->getRaster();
  const TPoint at        = convert(ras->getCenterD()) + TPoint(20, 10);
  // (the base line is at the click)
  const auto isInk = [&](int x, int y) {
    const TPixelCM32 p = ras->pixels(at.y + y)[at.x + x];
    return p.getTone() == 0 && p.getInk() == 1;
  };
  ASSERT_FALSE(isInk(5, 5));
  click(TPointD(20, 10));
  type(L"Ho");
  click(TPointD(-200, -150));  // elsewhere: that places it
  EXPECT_TRUE(isInk(5, 5));
  EXPECT_TRUE(isInk(5, 30));
  EXPECT_FALSE(isInk(19, 5)) << "between the letters";
  EXPECT_TRUE(isInk(21 + 2, 5));
  EXPECT_FALSE(isInk(21 + 9, 9)) << "in the o";
  EXPECT_FALSE(isInk(5, 38));
  TUndoManager::manager()->undo();
  EXPECT_FALSE(isInk(5, 5));
}

TEST_F(TypeToolTest, TheCursorGoesWhereItIsPut) {
  start(TTool::ToonzImage);
  TypeTool *tool = dynamic_cast<TypeTool *>(m_tool);
  ASSERT_TRUE(tool);
  set("Text History", L"1");  // keeps the text in the draft
  const auto text = [&] { return tool->textHistory().draft().source; };
  tool->textHistory().setDraftSource(L"");
  click(TPointD(0, 0));
  type(L"abcd");
  click(TPointD(43, 5));  // letters are 21 wide
  type(L"X");
  EXPECT_EQ(text(), L"abXcd");
  key(TKeyEvent::Key_Left);
  key(TKeyEvent::Key_Backspace);
  EXPECT_EQ(text(), L"aXcd");
  key(TKeyEvent::Key_Delete);
  EXPECT_EQ(text(), L"acd");
  key(TKeyEvent::Key_End);
  key(TKeyEvent::Key_Return);
  type(L"ef");
  key(TKeyEvent::Key_Up);
  type(L"Y");
  EXPECT_EQ(text(), L"acYd\nef");
  key(TKeyEvent::Key_Home);
  type(L"Z");
  EXPECT_EQ(text(), L"ZacYd\nef");

  // what an input method composes is replaced by what follows
  tool->onInputText(L"k", L"", 0, 0);
  EXPECT_EQ(text(), L"ZkacYd\nef");
  tool->onInputText(L"", L"\u6f22", 0, 0);
  EXPECT_EQ(text(), L"Z\u6f22acYd\nef");

  // and it is remembered
  key(TKeyEvent::Key_Escape);
  ASSERT_FALSE(tool->textHistory().entries().empty());
  EXPECT_EQ(tool->textHistory().entries()[0].source, L"Z\u6f22acYd\nef");
  EXPECT_EQ(saved("History/1/Source"), L"Z\u6f22acYd\nef");
  EXPECT_EQ(saved("History/1/FontFamily"), L"Boxes");
  EXPECT_EQ(saved("General/EditorEnabled"), L"true");
  tool->textHistory().clear();
}

TEST_F(TypeToolTest, MarkdownNeedsAServiceThatLaysItOut) {
  TToolServices::install(&m_services);
  start();
  TypeTool *tool = dynamic_cast<TypeTool *>(m_tool);
  set("Text History", L"1");
  TypeToolTextEntry draft;
  draft.source = L"# title";
  draft.format = TypeToolTextFormat::Markdown;
  tool->textHistory().setDraft(draft);
  const int before = strokes();
  click(TPointD(0, 0));
  key(TKeyEvent::Key_Escape);
  EXPECT_EQ(m_services.warnings.size(), 1u);
  EXPECT_EQ(strokes(), before);
  tool->reset();
  tool->textHistory().setDraft(TypeToolTextEntry());
}

//-----------------------------------------------------------------------------

TEST(TypeToolTexts, NamesSizesAndLines) {
  EXPECT_EQ(normalizedText(L"a\r\nb\rc\nd\r\r\ne\r"), L"a\nb\nc\nd\n\ne\n");
  EXPECT_EQ(fontSizeFrom(L"70"), 70);
  EXPECT_EQ(fontSizeFrom(L" +12 "), 12);
  EXPECT_EQ(fontSizeFrom(L"1000"), 1000);
  for (const wchar_t *bad :
       {L"", L"0", L"1001", L"99999999999", L"12a", L"-3", L"1.5"})
    EXPECT_EQ(fontSizeFrom(bad), 0) << ::testing::PrintToString(bad);
  EXPECT_EQ(textFormatFromName(L"markDown"), TypeToolTextFormat::Markdown);
  EXPECT_EQ(textFormatFromName(L""), TypeToolTextFormat::PlainText);
}

TEST(TypeToolTexts, TheHistoryKeepsTwentyAndNoTextTwice) {
  const TKeyValueStore::Factory factory =
      TKeyValueStore::setFactory(&openMemory);
  saved().clear();
  {
    TypeToolTextHistory history;
    history.load();
    for (int i = 0; i < 25; ++i) history.addEntry(std::to_wstring(i));
    history.addEntry(L"10");
    history.addEntry(L"");
    ASSERT_EQ(history.entries().size(), size_t(cTextHistoryLimit));
    EXPECT_EQ(history.entries()[0].source, L"10");
    EXPECT_EQ(history.entries()[1].source, L"24");
    history.setEnabled(true);
  }
  TypeToolTextHistory again;
  again.load();
  EXPECT_TRUE(again.isEnabled());
  ASSERT_EQ(again.entries().size(), size_t(cTextHistoryLimit));
  EXPECT_EQ(again.entries()[0].source, L"10");
  again.removeEntry(0);
  EXPECT_EQ(again.entries()[0].source, L"24");
  EXPECT_TRUE(saved().count("History/19/Source"));
  EXPECT_FALSE(saved().count("History/20/Source"));
  again.clear();
  for (const auto &value : saved())
    EXPECT_TRUE(value.first == "History/size" ||
                value.first.compare(0, 8, "History/") != 0)
        << value.first;
  saved().clear();
  TKeyValueStore::setFactory(factory);
}

TEST(TextOutlinesPath, InsideIsAsTheFillRuleSays) {
  using TTextOutlines::Path;
  Path ring;
  for (double r : {10.0, 5.0}) {  // circles, both the same way round
    const double c = 0.5522847498 * r;
    ring.moveTo(TPointD(r, 0));
    ring.cubicTo(TPointD(r, c), TPointD(c, r), TPointD(0, r));
    ring.cubicTo(TPointD(-c, r), TPointD(-r, c), TPointD(-r, 0));
    ring.cubicTo(TPointD(-r, -c), TPointD(-c, -r), TPointD(0, -r));
    ring.cubicTo(TPointD(c, -r), TPointD(r, -c), TPointD(r, 0));
  }
  EXPECT_FALSE(ring.contains(TPointD(0, 0)));
  EXPECT_TRUE(ring.contains(TPointD(5, 5)));
  EXPECT_FALSE(ring.contains(TPointD(7.5, 7.5)));
  ring.winding = true;
  EXPECT_TRUE(ring.contains(TPointD(0, 0)));

  Path open;  // closed by itself
  open.moveTo(TPointD(0, 0));
  open.lineTo(TPointD(10, 0));
  open.lineTo(TPointD(10, 10));
  EXPECT_TRUE(open.contains(TPointD(7, 3)));
  EXPECT_FALSE(open.contains(TPointD(3, 7)));
  EXPECT_TRUE(open.transformed(TScale(-1, 1)).contains(TPointD(-7, 3)));
}
