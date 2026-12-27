#pragma once

#ifndef TOOL_DRAWING_ENV_H
#define TOOL_DRAWING_ENV_H

// An application and a viewer for the tools to draw in, and the comparison of
// what they draw with what is recorded. See test_tool_drawing.cpp.

#include <gtest/gtest.h>

#include "toonzlib_test_env.h"

#include "tapplicationqt.h"
#include "tgl.h"
#include "tofflinegl.h"
#include "tproperty.h"
#include "tthread.h"
#include "tundo.h"
#include "toonzqt/icongenerator.h"
#include "tools/tool.h"
#include "tools/toolviewer.h"
#include "tools/toolcommandids.h"
#include "tools/toolhandle.h"
#include "toonzqt/tselectionhandle.h"
#include "tvectorimage.h"
#include "tstroke.h"

#include "toonz/gltoolpainter.h"
#include "toonz/hook.h"
#include "tpalette.h"
#include "toonz/onionskinmask.h"
#include "toonz/openglpainter.h"
#include "toonz/stage.h"
#include "toonz/stagevisitor.h"
#include "toonz/tcolumnhandle.h"
#include "toonz/toonzscene.h"
#include "toonz/tstageobjectid.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txsheet.h"
#include "toonz/txshcell.h"
#include "toonz/txshsimplelevel.h"

#include "tfunctorinvoker.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QImage>
#include <QStringList>

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <string>

namespace nexttoonz_test {

const TDimension kSize(640, 480);

//-----------------------------------------------------------------------------

class Application final : public TApplicationQt {
public:
  mutable TFrameHandle frame;
  mutable TXshLevelHandle level;
  mutable TXsheetHandle xsheet;
  mutable TObjectHandle object;
  mutable TColumnHandle column;
  mutable TSceneHandle scene;
  mutable ToolHandle tool;
  mutable TOnionSkinMaskHandle onionSkin;
  mutable TFxHandle fx;
  mutable PaletteController palettes;

  TFrameHandle *getCurrentFrame() const override { return &frame; }
  TXshLevelHandle *getCurrentLevel() const override { return &level; }
  TXsheetHandle *getCurrentXsheet() const override { return &xsheet; }
  TObjectHandle *getCurrentObject() const override { return &object; }
  TColumnHandle *getCurrentColumn() const override { return &column; }
  TSceneHandle *getCurrentScene() const override { return &scene; }
  ToolHandle *getCurrentTool() const override { return &tool; }
  TSelectionHandle *getCurrentSelection() const override {
    return TSelectionHandle::getCurrent();
  }
  TOnionSkinMaskHandle *getCurrentOnionSkin() const override {
    return &onionSkin;
  }
  TPaletteHandle *getCurrentPalette() const override {
    return palettes.getCurrentPalette();
  }
  TFxHandle *getCurrentFx() const override { return &fx; }
  PaletteController *getPaletteController() const override { return &palettes; }
  TColorStyle *getCurrentLevelStyle() const override {
    TXshSimpleLevel *sl = level.getSimpleLevel();
    return sl && sl->getPalette() ? sl->getPalette()->getStyle(1) : nullptr;
  }
  int getCurrentLevelStyleIndex() const override { return 1; }
  void setCurrentLevelStyleIndex(int, bool) override {}
};

//-----------------------------------------------------------------------------

// A viewer never shown: the view, and under the pointer what a case says.
class Viewer final : public TToolViewer {
public:
  TAffine view;
  double pixelSize   = 1;
  double devPixRatio = 1;
  //! What a tool asks to have redrawn; empty: all of it (bench_drags.cpp).
  std::function<void(const TRectD &)> invalidated;

  double getPixelSize() const override { return pixelSize; }
  double getDevPixRatio() const override { return devPixRatio; }
  void invalidateAll() override {}
  void GLInvalidateAll() override {
    if (invalidated) invalidated(TRectD());
  }
  void GLInvalidateRect(const TRectD &rect) override {
    if (invalidated) invalidated(rect);
  }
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
  std::function<int(const TPointD &)> picked;
  int pick(const TPointD &p) override { return picked ? picked(p) : -1; }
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
    return tglReadPixels(rect);
  }
  TRectD getGeometry() const override {
    return TRectD(0, 0, kSize.lx, kSize.ly);
  }
};

//-----------------------------------------------------------------------------

class ToolDrawing : public ::testing::Test {
public:
  // for the whole process: the tools keep what they are given
  static Application &app() {
    static Application *a = [] {
      // for the icons of what a tool changes
      TThread::init();
      IconGenerator::setFilmstripIconSize(TDimension(80, 60));
      // the Plastic tool gets its modes there
      TTool::updateToolsPropertiesTranslation();
      return new Application;
    }();
    return *a;
  }
  static Viewer &viewer() {
    static Viewer *v = new Viewer;
    return *v;
  }

  void TearDown() override {
    // what the tools have put off
    QCoreApplication::sendPostedEvents(TFunctorInvoker::instance());
    // what can be undone holds objects of kinds gone at the program's end
    TUndoManager::manager()->reset();
  }

  std::unique_ptr<ToonzScene> m_scene;
  TTool *m_tool = nullptr;

  void open(const std::string &name) {
    m_scene.reset(new ToonzScene());
    m_scene->load(fixturePath("scenes/" + name + ".tnz"));
    TXsheet *xsh = m_scene->getXsheet();
    app().scene.setScene(m_scene.get());
    app().xsheet.setXsheet(xsh);
    app().frame.setFrame(0);
    app().column.setColumnIndex(0);
    app().object.setObjectId(TStageObjectId::ColumnId(0));
    app().level.setLevel(xsh->getCell(0, 0).m_level.getPointer());
    TTool::setApplication(&app());
  }

  TXshSimpleLevel *level() const {
    return m_scene->getXsheet()->getCell(0, 0).getSimpleLevel();
  }
  TVectorImageP image() const {
    return m_scene->getXsheet()->getCell(0, 0).getImage(false);
  }

  void use(const char *name, TTool::ToolTargetType target, double zoom = 0.8) {
    m_tool = TTool::getTool(name, target);
    ASSERT_TRUE(m_tool) << name;
    viewer().view = TTranslation(0.37, -0.21) * TRotation(7) * TScale(zoom);
    m_tool->setViewer(&viewer());
    m_tool->updateMatrix();
    viewer().pixelSize = 1 / zoom;
    viewer().picked      = nullptr;
    viewer().devPixRatio = 1;
    // the current tool, activated; again if another case had it
    if (app().tool.getTool() == m_tool) app().tool.setTool(T_Hand);
    app().tool.onImageChanged(TImage::VECTOR);
    app().tool.setTool(name);
    m_tool->onEnter();
  }

  // a property of the tool, by its name; the value as shown in the options
  void set(const std::string &name, const std::wstring &value) {
    for (int i = 0; TPropertyGroup *group = m_tool->getProperties(i); ++i)
      if (TProperty *p = group->getProperty(name)) {
        auto *e = dynamic_cast<TEnumProperty *>(p);
        auto *b = dynamic_cast<TBoolProperty *>(p);
        ASSERT_TRUE(e || b) << name;
        if (e) {
          const auto &range = e->getRange();
          ASSERT_TRUE(std::count(range.begin(), range.end(), value)) << name;
          e->setValue(value);
        } else
          b->setValue(value == L"1");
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

  // A handle under the pointer as the viewer finds it: the last one drawn
  // that touches a box of 5 x 5 pixels. \p at is in pixels from the bottom
  // left.
  int select(const TPointD &at) {
    TToolHitTester tester(TCanvasIRect(0, 0, kSize.lx, kSize.ly),
                          TTranslation(0.5 * kSize.lx, 0.5 * kSize.ly),
                          TPointD(), at);
    paint(tester.painter());
    return tester.hit();
  }

  // The handles found over the whole picture, every \p step pixels.
  void checkPicking(const std::string &name, int step = 6) {
    if (HasFatalFailure()) return;
    begin();
    viewer().picked = [this](const TPointD &p) { return select(p); };
    std::string map;
    std::map<int, int> found;
    for (int y = 0; y < kSize.ly; y += step)
      for (int x = 0; x < kSize.lx; x += step) {
        const int id = m_tool->pick(TPointD(x + 0.25, y + 0.25));
        map += std::to_string(id) + (x + step < kSize.lx ? " " : "\n");
        ++found[id];
      }
    viewer().picked = nullptr;
    end();
    EXPECT_GT(found.size(), 1u) << name;
    if (qEnvironmentVariableIsSet("NEXTTOONZ_TOOL_PICTURES")) {
      QFile file(qEnvironmentVariable("NEXTTOONZ_TOOL_PICTURES") + "/" +
                 QString::fromStdString(name) + ".txt");
      if (file.open(QIODevice::WriteOnly)) file.write(map.c_str());
    }
    pin(name, QCryptographicHash::hash(QByteArray::fromStdString(map),
                                       QCryptographicHash::Sha256)
                  .toHex()
                  .left(32));
  }

  // what is drawn in place of the tool, if given
  std::function<void(TToolPainter &)> m_paint;

  void paint() {
    TGlToolPainter gl;
    paint(gl.painter());
  }

  void paint(TToolPainter &painter) {
    if (m_paint) {
      m_paint(painter);
      return;
    }
    painter.save();
    painter.concat(viewer().view * m_tool->getMatrix());
    viewer().pixelSize = painter.pixelSize();
    m_tool->draw(painter);
    painter.restore();
  }

  // as SceneViewer::drawScene() finds things
  TOfflineGL *begin() {
    static TOfflineGL *offline = new TOfflineGL(kSize);
    offline->makeCurrent();
    offline->clear(TPixel32(230, 230, 230));
    glPushMatrix();
    glLoadIdentity();
    glTranslated(0.5 * kSize.lx, 0.5 * kSize.ly, 0);
    glColor4d(0, 0, 0, 1);  // what is drawn without a colour of its own
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    m_offline = offline;
    return offline;
  }
  void end() {
    EXPECT_EQ(glGetError(), GLenum(GL_NO_ERROR));
    glPopMatrix();
    m_renderer = QString("%1 | %2")
                     .arg((const char *)glGetString(GL_RENDERER))
                     .arg((const char *)glGetString(GL_VERSION));
    m_offline->doneCurrent();
  }

  TRaster32P picture() {
    TOfflineGL *offline = begin();
    paint();
    glFinish();
    TRaster32P copy = offline->getRaster()->clone();
    end();
    return copy;
  }

  TOfflineGL *m_offline = nullptr;
  QString m_renderer;

  // What is drawn now, hashed; twice the same.
  QByteArray draw(const std::string &name, int *drawnPixels = nullptr) {
    const TRaster32P first = picture(), ras = picture();
    int drawn = 0, differing = 0;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QImage image(kSize.lx, kSize.ly, QImage::Format_RGB32);
    for (int y = 0; y < kSize.ly; ++y)
      for (int x = 0; x < kSize.lx; ++x) {
        const TPixel32 p = ras->pixels(y)[x];
        drawn += p.r != 230 || p.g != 230 || p.b != 230;
        differing += p != first->pixels(y)[x];
        const char c[3] = {char(p.r), char(p.g), char(p.b)};
        hash.addData(c, 3);
        image.setPixel(x, kSize.ly - 1 - y, qRgb(p.r, p.g, p.b));
      }
    EXPECT_EQ(differing, 0) << name;
    if (drawnPixels) *drawnPixels = drawn;
    if (qEnvironmentVariableIsSet("NEXTTOONZ_TOOL_PICTURES"))
      image.save(qEnvironmentVariable("NEXTTOONZ_TOOL_PICTURES") + "/" +
                 QString::fromStdString(name) + ".png");
    return hash.result().toHex().left(32);
  }

  void check(const std::string &name) {
    if (HasFatalFailure()) return;
    int drawn             = 0;
    const QByteArray hash = draw(name, &drawn);
    EXPECT_GT(drawn, 20) << name;
    pin(name, hash);
  }

  // Compares with what is recorded for this driver, or records it.
  void pin(const std::string &name, const QByteArray &hash) {
    const QString key = m_renderer + "\t" + QString::fromStdString(name) + "\t";
    const QString line = key + QString::fromLatin1(hash);
    QFile file(QString::fromUtf8(NEXTTOONZ_TOONZLIB_DATA_DIR) + "/tools.txt");
    QStringList lines;
    if (file.open(QIODevice::ReadOnly))
      lines = QString::fromUtf8(file.readAll()).split('\n', Qt::SkipEmptyParts);
    file.close();
    const QStringList mine = lines.filter(key);
    if (qEnvironmentVariableIsSet("NEXTTOONZ_PINNED_WRITE")) {
      for (const QString &l : mine) lines.removeAll(l);
      lines << line;
      lines.sort();
      ASSERT_TRUE(file.open(QIODevice::WriteOnly));
      file.write((lines.join('\n') + "\n").toUtf8());
      return;
    }
    if (mine.isEmpty())
      GTEST_SKIP() << "nothing recorded for this driver; its line would be\n"
                   << line.toStdString();
    EXPECT_EQ(mine.first().toStdString(), line.toStdString());
  }
};

}  // namespace nexttoonz_test

#endif
