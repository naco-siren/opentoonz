// What the tools draw on the viewer (TTool::draw()), pinned before step 7 of
// doc/nexttoonz_phase3_canvas.md takes it from OpenGL to the canvas. Each
// case puts a tool in a state with a few mouse events, over a scene of the
// reference project, and draws it as SceneViewer::drawScene() does. And the
// scenes themselves as it draws them, with Stage::OpenGlPainter (step 5).
//
// The pixels depend on the OpenGL driver, so data/tools.txt has a line per
// driver: <GL_RENDERER | GL_VERSION>, tab, case, tab, hash. A driver with no
// line for a case skips it. With NEXTTOONZ_PINNED_WRITE set, the lines of
// this driver are written; with NEXTTOONZ_TOOL_PICTURES=<folder>, the
// pictures (PNG). Whatever the driver, each case has to draw something and
// to draw it twice the same.

#include <gtest/gtest.h>

#include "toonzlib_test_env.h"

#include "tapplicationqt.h"
#include "tgl.h"
#include "tofflinegl.h"
#include "tproperty.h"
#include "tools/tool.h"
#include "tools/toolviewer.h"
#include "tools/toolcommandids.h"
#include "tools/toolhandle.h"
#include "toonzqt/tselectionhandle.h"
#include "tvectorimage.h"
#include "tstroke.h"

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

#include <QCryptographicHash>
#include <QFile>
#include <QImage>
#include <QStringList>

#include <functional>
#include <memory>
#include <string>

namespace {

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
  PaletteController *getPaletteController() const override {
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

// A viewer never shown: the view, and nothing under the pointer.
class Viewer final : public TToolViewer {
public:
  TAffine view;
  double pixelSize = 1;

  double getPixelSize() const override { return pixelSize; }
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
  TPointD winToWorld(const TPointD &p) const override {
    return view.inv() * p;
  }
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
  TRectD getGeometry() const override {
    return TRectD(0, 0, kSize.lx, kSize.ly);
  }
};

//-----------------------------------------------------------------------------

class ToolDrawing : public ::testing::Test {
protected:
  // for the whole process: the tools keep what they are given
  static Application &app() {
    static Application *a = new Application;
    return *a;
  }
  static Viewer &viewer() {
    static Viewer *v = new Viewer;
    return *v;
  }

  std::unique_ptr<ToonzScene> m_scene;
  TTool *m_tool = nullptr;

  void open(const std::string &name) {
    m_scene.reset(new ToonzScene());
    m_scene->load(nexttoonz_test::fixturePath("scenes/" + name + ".tnz"));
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

  void use(const char *name, TTool::ToolTargetType target,
           double zoom = 0.8) {
    m_tool = TTool::getTool(name, target);
    ASSERT_TRUE(m_tool) << name;
    viewer().view = TTranslation(0.37, -0.21) * TRotation(7) * TScale(zoom);
    m_tool->setViewer(&viewer());
    m_tool->updateMatrix();
    viewer().pixelSize = 1 / zoom;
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
        ASSERT_TRUE(e) << name;
        e->setValue(value);
        m_tool->onPropertyChanged(name);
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

  // what is drawn in place of the tool, if given
  std::function<void()> m_paint;

  TRaster32P picture() {
    static TOfflineGL *offline = new TOfflineGL(kSize);
    offline->makeCurrent();
    offline->clear(TPixel32(230, 230, 230));
    glPushMatrix();
    glLoadIdentity();
    glTranslated(0.5 * kSize.lx, 0.5 * kSize.ly, 0);
    // SceneViewer::drawScene()
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (m_paint)
      m_paint();
    else {
      tglMultMatrix(viewer().view * m_tool->getMatrix());
      viewer().pixelSize = sqrt(tglGetPixelSize2());
      m_tool->draw();
    }
    EXPECT_EQ(glGetError(), GLenum(GL_NO_ERROR));
    glPopMatrix();
    glFinish();
    TRaster32P copy = offline->getRaster()->clone();
    m_renderer      = QString("%1 | %2")
                     .arg((const char *)glGetString(GL_RENDERER))
                     .arg((const char *)glGetString(GL_VERSION));
    offline->doneCurrent();
    return copy;
  }

  QString m_renderer;

  void check(const std::string &name) {
    if (HasFatalFailure()) return;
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
    EXPECT_GT(drawn, 20) << name;
    EXPECT_EQ(differing, 0) << name;
    if (qEnvironmentVariableIsSet("NEXTTOONZ_TOOL_PICTURES"))
      image.save(qEnvironmentVariable("NEXTTOONZ_TOOL_PICTURES") + "/" +
                 QString::fromStdString(name) + ".png");

    const QString key = m_renderer + "\t" + QString::fromStdString(name) + "\t";
    const QString line = key + hash.result().toHex().left(32);
    QFile file(QString::fromUtf8(NEXTTOONZ_TOONZLIB_DATA_DIR) + "/tools.txt");
    QStringList lines;
    if (file.open(QIODevice::ReadOnly))
      lines = QString::fromUtf8(file.readAll())
                  .split('\n', Qt::SkipEmptyParts);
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

}  // namespace

//-----------------------------------------------------------------------------

TEST_F(ToolDrawing, Ruler) {
  open("vector_basic");
  use(T_Ruler, TTool::VectorImage);
  move(TPointD(-120, -60));
  down(TPointD(-120, -60));
  drag(TPointD(100, 75));
  check("ruler_dragged");
  up(TPointD(100, 75));
  move(TPointD(-10, 7.5));  // near it: green
  check("ruler_highlighted");
}

TEST_F(ToolDrawing, ControlPointEditor) {
  open("vector_basic");
  use(T_ControlPointEditor, TTool::VectorImage);
  ASSERT_GT(image()->getStrokeCount(), 0u);
  const TPointD on = image()->getStroke(0)->getPoint(0.3);
  move(on);
  down(on);
  up(on);
  check("control_points");
}

TEST_F(ToolDrawing, Pump) {
  open("vector_basic");
  use(T_Pump, TTool::VectorImage);
  const TPointD on = image()->getStroke(0)->getPoint(0.3);
  move(on + TPointD(50, 50));
  move(on);
  check("pump_near_a_stroke");
}

TEST_F(ToolDrawing, VectorSelection) {
  open("vector_basic");
  use(T_Selection, TTool::VectorImage, 0.3);
  const TRectD box = image()->getBBox().enlarge(20);
  down(box.getP00());
  drag(0.5 * (box.getP00() + box.getP11()));
  drag(box.getP11());
  check("selection_rectangle");
  up(box.getP11());
  check("selection");
}

TEST_F(ToolDrawing, Hook) {
  open("vector_basic");
  use(T_Hook, TTool::VectorImage);
  for (const TPointD &p : {TPointD(-80, 30), TPointD(60, -40)}) {
    move(p);
    down(p);
    up(p);
  }
  check("hooks");
}

TEST_F(ToolDrawing, Tracker) {
  open("vector_basic");
  Hook *hook = level()->getHookSet()->addHook();
  hook->setAPos(TFrameId(1), TPointD(40, 20));
  hook->setTrackerObjectId(0);
  hook->setTrackerRegionHeight(60);
  hook->setTrackerRegionWidth(90);
  use(T_Tracker, TTool::VectorImage);
  check("tracker");
}

TEST_F(ToolDrawing, Animate) {
  open("vector_basic");
  use(T_Edit, TTool::VectorImage);
  for (const wchar_t *axis :
       {L"Position", L"Rotation", L"Scale", L"Shear", L"Center", L"All"}) {
    set("Active Axis", axis);
    check("animate_" + std::string(axis, axis + wcslen(axis)));
  }
}

TEST_F(ToolDrawing, Skeleton) {
  open("vector_basic");
  use(T_Skeleton, TTool::VectorImage);
  check("skeleton_build");
  set("Mode:", L"Animate");
  check("skeleton_animate");
}

TEST_F(ToolDrawing, Geometric) {
  open("vector_basic");
  use(T_Geometric, TTool::VectorImage);
  for (const wchar_t *shape : {L"Rectangle", L"Circle", L"Ellipse"}) {
    set("Shape:", shape);
    move(TPointD(-100, -50));
    down(TPointD(-100, -50));
    drag(TPointD(80, 70));
    check("geometric_" + std::string(shape, shape + wcslen(shape)));
    m_tool->onDeactivate();
    m_tool->onActivate();
  }
}

TEST_F(ToolDrawing, Eraser) {
  open("vector_basic");
  use(T_Eraser, TTool::VectorImage);
  move(TPointD(30, 40));
  check("vector_eraser");
}

TEST_F(ToolDrawing, Brush) {
  open("vector_basic");
  use(T_Brush, TTool::VectorImage);
  move(TPointD(30, 40));
  check("vector_brush");
}

TEST_F(ToolDrawing, Scenes) {
  const TAffine view =
      TTranslation(0.37, -0.21) * TRotation(7) * TScale(0.4);
  for (const char *name : {"vector_basic", "raster_png_basic",
                           "toonz_raster_basic", "pegbar_hierarchy"}) {
    open(name);
    for (bool onionSkin : {false, true}) {
      m_paint = [&] {
        ImagePainter::VisualSettings vs;
        Stage::OpenGlPainter painter(
            view, TRect(0, 0, kSize.lx - 1, kSize.ly - 1), vs, true, false);
        OnionSkinMask mask;
        mask.enable(onionSkin);
        mask.setMos(-1, true);
        mask.setMos(1, true);
        Stage::VisitArgs args;
        args.m_scene = m_scene.get();
        args.m_xsh   = m_scene->getXsheet();
        args.m_row   = 2;
        args.m_col   = 0;
        args.m_osm   = &mask;
        Stage::visit(painter, args);
      };
      check(std::string("scene_") + name + (onionSkin ? "_onion_skin" : ""));
    }
  }
}
