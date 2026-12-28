// The undo of a changed style (PaletteCmd::addStyleChangedUndo), which the
// style editors of all shells give to the undo manager.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tcolorstyles.h"
#include "toonz/palettecmd.h"
#include "toonz/tpalettehandlecore.h"
#include "tpalette.h"
#include "tundo.h"

#include <algorithm>
#include <memory>
#include <vector>

namespace {

class StyleChangedUndo : public ::testing::Test {
protected:
  TPaletteP m_palette = new TPalette();
  TPaletteHandleCore m_handle;
  std::vector<TPaletteHandleCore::Event> m_events;

  void SetUp() override {
    TUndoManager::manager()->reset();
    m_palette->setPaletteName(L"Pal");
    m_palette->setStyle(1, TPixel32(1, 2, 3));
    m_palette->getStyle(1)->setName(L"old");
    m_handle.setPalette(m_palette.getPointer(), 1);
    m_handle.addListener(
        [this](TPaletteHandleCore::Event e, bool) { m_events.push_back(e); });
  }
  void TearDown() override { TUndoManager::manager()->reset(); }

  // as an editor does it
  void change(const TPixel32 &color, const std::wstring &name, bool isEdited) {
    std::unique_ptr<TColorStyle> old(m_palette->getStyle(1)->clone()),
        now(old->clone());
    now->setMainColor(color);
    now->setName(name);
    now->setIsEditedFlag(isEdited);
    m_palette->setStyle(1, now->clone());
    PaletteCmd::addStyleChangedUndo(&m_handle, 1, *old, *now);
  }
  void expect(const TPixel32 &color, const std::wstring &name, bool isEdited) {
    const TColorStyle *style = m_palette->getStyle(1);
    EXPECT_EQ(style->getMainColor(), color);
    EXPECT_EQ(style->getName(), name);
    EXPECT_EQ(style->getIsEditedFlag(), isEdited);
  }
};

TEST_F(StyleChangedUndo, GoesBackAndForth) {
  change(TPixel32(40, 50, 60, 70), L"new", true);
  TUndoManager *undos = TUndoManager::manager();
  ASSERT_EQ(undos->getHistoryCount(), 1);
  EXPECT_EQ(undos->getUndoItem(1)->getHistoryString(),
            L"Change Style   Palette : Pal  Style#1  [R1 G2 B3] -> [R40 G50 "
            L"B60]");

  m_palette->setDirtyFlag(false);
  m_events.clear();
  undos->undo();
  expect(TPixel32(1, 2, 3), L"old", false);
  // (it says so, and leaves the dirty flag: another palette may be current)
  EXPECT_EQ(std::count(m_events.begin(), m_events.end(),
                       TPaletteHandleCore::Event::ColorStyleChanged),
            1);
  EXPECT_FALSE(m_palette->getDirtyFlag());

  undos->redo();
  expect(TPixel32(40, 50, 60, 70), L"new", true);
}

TEST_F(StyleChangedUndo, IsOfThePaletteItWasMadeFor) {
  change(TPixel32(40, 50, 60), L"new", false);
  TPaletteP other = new TPalette();
  other->setStyle(1, TPixel32(9, 9, 9));
  m_handle.setPalette(other.getPointer(), 1);
  TUndoManager::manager()->undo();
  expect(TPixel32(1, 2, 3), L"old", false);
  EXPECT_EQ(other->getStyle(1)->getMainColor(), TPixel32(9, 9, 9));
}

TEST_F(StyleChangedUndo, ChangesTheKeyframeItWasMadeAt) {
  m_palette->setFrame(4);
  m_palette->setKeyframe(1, 4);
  change(TPixel32(40, 50, 60), L"new", false);
  m_palette->setKeyframe(1, 4);  // (as an editor does)

  TUndoManager::manager()->undo();
  m_palette->setFrame(9);
  m_palette->setFrame(4);  // the style is what the keyframe says
  EXPECT_EQ(m_palette->getStyle(1)->getMainColor(), TPixel32(1, 2, 3));
  TUndoManager::manager()->redo();
  m_palette->setFrame(9);
  m_palette->setFrame(4);
  EXPECT_EQ(m_palette->getStyle(1)->getMainColor(), TPixel32(40, 50, 60));
}

TEST_F(StyleChangedUndo, WithoutAPaletteThereIsNone) {
  std::unique_ptr<TColorStyle> style(m_palette->getStyle(1)->clone());
  m_handle.setPalette(nullptr);
  PaletteCmd::addStyleChangedUndo(&m_handle, 1, *style, *style);
  PaletteCmd::addStyleChangedUndo(nullptr, 1, *style, *style);
  EXPECT_EQ(TUndoManager::manager()->getHistoryCount(), 0);
}

}  // namespace
