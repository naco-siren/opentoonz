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

#include "tool_drawing_env.h"

using namespace nexttoonz_test;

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
      m_paint = [&](TToolPainter &) {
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
