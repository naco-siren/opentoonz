#pragma once

#ifndef TOOLS_TEST_ENV_H
#define TOOLS_TEST_ENV_H

// An application and a viewer for the tools, without Qt: what a native shell
// has to give them.

#include <gtest/gtest.h>

#include "toonzlib_test_env.h"

#include "tools/tool.h"
#include "tools/toolcommandids.h"
#include "tools/toolhandlecore.h"
#include "tools/toolservices.h"
#include "tools/toolviewport.h"

#include "toonz/palettecontrollercore.h"
#include "toonz/tapplication.h"
#include "toonz/tcolumnhandlecore.h"
#include "toonz/tframehandlecore.h"
#include "toonz/tfxhandlecore.h"
#include "toonz/tobjecthandlecore.h"
#include "toonz/tonionskinmaskhandlecore.h"
#include "toonz/toonzscene.h"
#include "toonz/tpalettehandlecore.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/tselectionhandlecore.h"
#include "toonz/tstageobjectid.h"
#include "toonz/txshcell.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshlevelhandlecore.h"
#include "toonz/txshsimplelevel.h"

#include "tpalette.h"
#include "tproperty.h"
#include "tundo.h"
#include "tvectorimage.h"

#include <algorithm>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace nexttoonz_test {

// The scene is the handle's; the one before it goes when the other handles
// have left it.
class ToolsSceneHandle final : public TSceneHandleCore {
  std::unique_ptr<ToonzScene> m_old;
  void disposeScene(ToonzScene *scene) override { m_old.reset(scene); }

public:
  void forgetOldScene() { m_old.reset(); }
};

class ToolsApplication final : public TApplication {
public:
  mutable TFrameHandleCore frame;
  mutable TXshLevelHandleCore level;
  mutable TXsheetHandleCore xsheet;
  mutable TObjectHandleCore object;
  mutable TColumnHandleCore column;
  mutable ToolsSceneHandle scene;
  mutable ToolHandleCore tool;
  mutable TOnionSkinMaskHandleCore onionSkin;
  mutable TFxHandleCore fx;
  mutable PaletteControllerCore palettes;

  TFrameHandleCore *getCurrentFrame() const override { return &frame; }
  TXshLevelHandleCore *getCurrentLevel() const override { return &level; }
  TXsheetHandleCore *getCurrentXsheet() const override { return &xsheet; }
  TObjectHandleCore *getCurrentObject() const override { return &object; }
  TColumnHandleCore *getCurrentColumn() const override { return &column; }
  TSceneHandleCore *getCurrentScene() const override { return &scene; }
  ToolHandleCore *getCurrentTool() const override { return &tool; }
  TSelectionHandleCore *getCurrentSelection() const override {
    return TSelectionHandleCore::getCurrent();
  }
  TOnionSkinMaskHandleCore *getCurrentOnionSkin() const override {
    return &onionSkin;
  }
  TPaletteHandleCore *getCurrentPalette() const override {
    return palettes.getCurrentPalette();
  }
  TFxHandleCore *getCurrentFx() const override { return &fx; }
  PaletteControllerCore *getPaletteController() const override {
    return &palettes;
  }
  TColorStyle *getCurrentLevelStyle() const override {
    TXshSimpleLevel *sl = level.getSimpleLevel();
    return sl && sl->getPalette() ? sl->getPalette()->getStyle(1) : nullptr;
  }
  int getCurrentLevelStyleIndex() const override { return 1; }
  void setCurrentLevelStyleIndex(int, bool) override {}
};

//-----------------------------------------------------------------------------

// 640 x 480 pixels, never shown.
class ToolsViewport final : public TToolViewport {
public:
  TAffine view;

  double getPixelSize() const override {
    return 1 / std::sqrt(std::abs(view.det()));
  }
  double getDevPixRatio() const override { return 1; }
  void invalidateAll() override {}
  void GLInvalidateAll() override {}
  void GLInvalidateRect(const TRectD &) override {}
  void invalidateToolStatus() override {}
  TAffine getViewMatrix() const override { return view; }
  int posToColumnIndex(const TPointD &, double, bool) const override {
    return -1;
  }
  void posToColumnIndexes(const TPointD &, std::vector<int> &, double,
                          bool) const override {}
  int posToRow(const TPointD &, double, bool, bool) const override {
    return -1;
  }
  TPointD worldToPos(const TPointD &p) const override { return view * p; }
  int pick(const TPointD &) override { return -1; }
  TPointD winToWorld(const TPointD &p) const override { return view.inv() * p; }
  void pan(const TPointD &) override {}
  void zoom(const TPointD &, double) override {}
  void rotate(const TPointD &, double) override {}
  void rotate3D(double, double) override {}
  bool is3DView() const override { return false; }
  bool getIsFlippedX() const override { return false; }
  bool getIsFlippedY() const override { return false; }
  double projectToZ(const TPointD &) override { return 0; }
  TPointD getDpiScale() const override { return TPointD(1, 1); }
  int getVGuideCount() override { return 0; }
  int getHGuideCount() override { return 0; }
  double getHGuide(int) override { return 0; }
  double getVGuide(int) override { return 0; }
  void resetInputMethod() override {}
  void setFocus() override {}
  TRaster32P readPixels(const TRect &rect) override {
    TRaster32P ras(rect.getSize());
    ras->fill(TPixel32(230, 230, 230));
    return ras;
  }
  TRectD getGeometry() const override { return TRectD(0, 0, 640, 480); }
};

//-----------------------------------------------------------------------------

class ToolsTest : public ::testing::Test {
public:
  // for the whole process: the tools keep what they are given
  static ToolsApplication &app() {
    static ToolsApplication *a = [] {
      // the Plastic tool gets its modes there
      TTool::updateToolsPropertiesTranslation();
      return new ToolsApplication;
    }();
    return *a;
  }
  static ToolsViewport &viewer() {
    static ToolsViewport *v = new ToolsViewport;
    return *v;
  }

  // The tools are the process's: what a case set goes back, last first.
  std::vector<std::pair<TProperty *, std::string>> m_changed;

  void TearDown() override {
    for (auto it = m_changed.rbegin(); it != m_changed.rend(); ++it) {
      valueOf(it->first, &it->second);
      m_tool->onPropertyChanged(it->first->getName(), true);
    }
    m_changed.clear();
    TToolServices::install(nullptr);
    TUndoManager::manager()->reset();
  }

  ToonzScene *m_scene = nullptr;
  TTool *m_tool       = nullptr;

  void open(const std::string &name) {
    m_scene = new ToonzScene();
    m_scene->load(fixturePath("scenes/" + name + ".tnz"));
    TXsheet *xsh = m_scene->getXsheet();
    app().scene.setScene(m_scene);
    app().xsheet.setXsheet(xsh);
    app().frame.setFrame(0);
    app().column.setColumnIndex(0);
    app().object.setObjectId(TStageObjectId::ColumnId(0));
    app().level.setLevel(xsh->getCell(0, 0).m_level.getPointer());
    TTool::setApplication(&app());
    app().scene.forgetOldScene();
  }

  TImageP image() const {
    return m_scene->getXsheet()->getCell(0, 0).getImage(false);
  }

  void use(const char *name, TTool::ToolTargetType target, double zoom = 0.8) {
    m_tool = TTool::getTool(name, target);
    ASSERT_TRUE(m_tool) << name;
    viewer().view = TTranslation(0.37, -0.21) * TRotation(7) * TScale(zoom);
    m_tool->setViewer(&viewer());
    m_tool->updateMatrix();
    // the current tool, activated; again if another case had it
    if (app().tool.getTool() == m_tool) app().tool.setTool(T_Hand);
    app().tool.onImageChanged(target == TTool::VectorImage ? TImage::VECTOR
                              : target == TTool::ToonzImage
                                  ? TImage::TOONZ_RASTER
                                  : TImage::RASTER);
    app().tool.setTool(name);
    ASSERT_EQ(app().tool.getTool(), m_tool) << name;
    m_tool->onEnter();
  }

  // the value of a property as text, given one after setting it
  static std::string valueOf(TProperty *p, const std::string *value = nullptr) {
    std::ostringstream text;
    text.precision(17);
    if (auto *e = dynamic_cast<TEnumProperty *>(p)) {
      if (value) e->setIndex(std::stoi(*value));
      text << e->getIndex();
    } else if (auto *b = dynamic_cast<TBoolProperty *>(p)) {
      if (value) b->setValue(*value == "1");
      text << b->getValue();
    } else if (auto *n = dynamic_cast<TIntProperty *>(p)) {
      if (value) n->setValue(std::stoi(*value));
      text << n->getValue();
    } else if (auto *d = dynamic_cast<TDoubleProperty *>(p)) {
      if (value) d->setValue(std::stod(*value));
      text << d->getValue();
    }
    return text.str();
  }

  // a property of the tool, by its name; the value as shown in the options
  void set(const std::string &name, const std::wstring &value) {
    for (int i = 0; TPropertyGroup *group = m_tool->getProperties(i); ++i)
      if (TProperty *p = group->getProperty(name)) {
        m_changed.push_back({p, valueOf(p)});
        if (auto *e = dynamic_cast<TEnumProperty *>(p)) {
          const auto &range = e->getRange();
          ASSERT_TRUE(std::count(range.begin(), range.end(), value)) << name;
          e->setValue(value);
        } else if (auto *b = dynamic_cast<TBoolProperty *>(p))
          b->setValue(value == L"1");
        else if (auto *n = dynamic_cast<TIntProperty *>(p))
          n->setValue(std::stoi(value));
        else if (auto *d = dynamic_cast<TDoubleProperty *>(p))
          d->setValue(std::stod(value));
        else
          FAIL() << name;
        m_tool->onPropertyChanged(name, true);  // as the options bar
        return;
      }
    FAIL() << "no property " << name;
  }

  static TMouseEvent event(const TPointD &p) {
    TMouseEvent e;
    e.m_pos     = p;
    e.m_button  = TMouseEvent::LeftButton;
    e.m_buttons = TMouseEvent::LeftButton;
    return e;
  }
  void move(const TPointD &p) {
    TMouseEvent e = event(p);
    e.m_button = TMouseEvent::NoButton, e.m_buttons = TMouseEvent::NoButton;
    m_tool->mouseMove(p, e);
  }
  void down(const TPointD &p) { m_tool->leftButtonDown(p, event(p)); }
  void drag(const TPointD &p) { m_tool->leftButtonDrag(p, event(p)); }
  void up(const TPointD &p) { m_tool->leftButtonUp(p, event(p)); }
  void click(const TPointD &p) {
    move(p);
    down(p);
    up(p);
  }
  void doubleClick(const TPointD &p) {
    m_tool->leftButtonDoubleClick(p, event(p));
  }
};

}  // namespace nexttoonz_test

#endif
