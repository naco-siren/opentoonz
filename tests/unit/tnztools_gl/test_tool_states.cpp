// More of what the tools draw (see test_tool_drawing.cpp): every tool in the
// modes that draw something of their own, before, during and after a drag;
// the handles of every effect; the assistants; and which handle is found
// under the pointer, over the whole picture. Pinned before the batches of
// step 7 of doc/nexttoonz_phase3_canvas.md.

#include "tool_drawing_env.h"

#include "tfx.h"
#include "tmetaimage.h"
#include "tparamuiconcept.h"
#include "tools/assistant.h"
#include "tools/replicator.h"
#include "tools/stylepicker.h"
#include "tools/toolutils.h"
#include "toonz/fxdag.h"
#include "toonz/tcolumnfx.h"
#include "toonz/tcolumnfxset.h"
#include "toonz/tfxhandle.h"
#include "toonz/txshcolumn.h"

using namespace nexttoonz_test;

namespace {

enum Gesture { Drag, Clicks, Hover };

struct State {
  const char *name;
  const char *tool;
  TTool::ToolTargetType target;
  Gesture gesture;
  std::vector<std::pair<std::string, std::wstring>> options;
  int rounds = 1;  // of Clicks
};

const char *sceneFor(TTool::ToolTargetType target) {
  return target == TTool::VectorImage  ? "vector_basic"
         : target == TTool::ToonzImage ? "toonz_raster_basic"
                                       : "raster_png_basic";
}

TImage::Type imageFor(TTool::ToolTargetType target) {
  return target == TTool::VectorImage  ? TImage::VECTOR
         : target == TTool::ToonzImage ? TImage::TOONZ_RASTER
                                       : TImage::RASTER;
}

const TTool::ToolTargetType V = TTool::VectorImage, T = TTool::ToonzImage,
                            R = TTool::RasterImage;

const std::vector<State> states = {
    {"v_selection_freehand", T_Selection, V, Drag, {{"Type:", L"Freehand"}}},
    {"v_selection_polyline", T_Selection, V, Clicks, {{"Type:", L"Polyline"}}},
    {"v_selection_level", T_Selection, V, Hover, {{"Mode:", L"Whole Level"}}},
    {"t_selection_rect", T_Selection, T, Drag, {{"Type:", L"Rectangular"}}},
    {"t_selection_freehand", T_Selection, T, Drag, {{"Type:", L"Freehand"}}},
    {"t_selection_polyline", T_Selection, T, Clicks, {{"Type:", L"Polyline"}}},
    {"r_selection_rect", T_Selection, R, Drag, {{"Type:", L"Rectangular"}}},
    {"r_selection_freehand", T_Selection, R, Drag, {{"Type:", L"Freehand"}}},
    {"v_brush", T_Brush, V, Drag, {}},
    {"v_brush_range", T_Brush, V, Drag, {{"Range:", L"Linear"}}},
    {"t_brush", T_Brush, T, Drag, {}},
    {"t_brush_pencil", T_Brush, T, Drag, {{"Pencil", L"1"}}},
    {"r_brush", T_Brush, R, Drag, {}},
    {"t_paintbrush", T_PaintBrush, T, Drag, {}},
    {"t_paintbrush_lines", T_PaintBrush, T, Hover, {{"Mode:", L"Lines"}}},
    {"v_line", T_Geometric, V, Drag, {{"Shape:", L"Line"}}},
    {"v_polyline", T_Geometric, V, Clicks, {{"Shape:", L"Polyline"}}},
    {"v_arc", T_Geometric, V, Clicks, {{"Shape:", L"Arc"}}},
    {"v_multiarc", T_Geometric, V, Clicks, {{"Shape:", L"MultiArc"}}},
    {"v_polygon", T_Geometric, V, Drag, {{"Shape:", L"Polygon"}}},
    {"v_rotate_rect",
     T_Geometric,
     V,
     Drag,
     {{"Shape:", L"Rectangle"}, {"rotate", L"1"}}},
    {"t_rectangle", T_Geometric, T, Drag, {{"Shape:", L"Rectangle"}}},
    {"r_circle", T_Geometric, R, Drag, {{"Shape:", L"Circle"}}},
    {"v_type", T_Type, V, Clicks, {}},
    {"v_fill_rect", T_Fill, V, Drag, {{"Type:", L"Rectangular"}}},
    {"v_fill_freehand", T_Fill, V, Drag, {{"Type:", L"Freehand"}}},
    {"v_fill_polyline", T_Fill, V, Clicks, {{"Type:", L"Polyline"}}},
    {"v_fill_freepick", T_Fill, V, Drag, {{"Type:", L"Freepick"}}},
    {"v_fill_range",
     T_Fill,
     V,
     Drag,
     {{"Type:", L"Rectangular"}, {"Frame Range", L"1"}}},
    {"v_fill_normal_range",
     T_Fill,
     V,
     Clicks,
     {{"Type:", L"Normal"}, {"Frame Range", L"1"}}},
    {"t_fill_rect", T_Fill, T, Drag, {{"Type:", L"Rectangular"}}},
    {"t_fill_freehand", T_Fill, T, Drag, {{"Type:", L"Freehand"}}},
    {"t_fill_polyline", T_Fill, T, Clicks, {{"Type:", L"Polyline"}}},
    {"t_fill_savebox", T_Fill, T, Hover, {{"Savebox", L"1"}}},
    // twice around: the first one is for the first frame, the second fills
    {"t_fill_polyline_range",
     T_Fill,
     T,
     Clicks,
     {{"Type:", L"Polyline"}, {"Frame Range", L"1"}},
     2},
    {"t_fill_range",
     T_Fill,
     T,
     Drag,
     {{"Type:", L"Freehand"}, {"Frame Range", L"1"}}},
    {"t_fill_lines",
     T_Fill,
     T,
     Drag,
     {{"Type:", L"Normal"}, {"Mode:", L"Lines"}}},
    {"v_eraser_rect", T_Eraser, V, Drag, {{"Type:", L"Rectangular"}}},
    {"v_eraser_freehand", T_Eraser, V, Drag, {{"Type:", L"Freehand"}}},
    {"v_eraser_polyline", T_Eraser, V, Clicks, {{"Type:", L"Polyline"}}},
    {"v_eraser_segment", T_Eraser, V, Drag, {{"Type:", L"Segment"}}},
    {"v_eraser_range",
     T_Eraser,
     V,
     Drag,
     {{"Type:", L"Rectangular"}, {"Frame Range", L"1"}}},
    {"v_eraser_freehand_range",
     T_Eraser,
     V,
     Drag,
     {{"Type:", L"Freehand"}, {"Frame Range", L"1"}}},
    {"t_eraser_normal", T_Eraser, T, Hover, {{"Type:", L"Normal"}}},
    {"t_eraser_pencil",
     T_Eraser,
     T,
     Hover,
     {{"Type:", L"Normal"}, {"Pencil Mode", L"1"}}},
    {"t_eraser_rect", T_Eraser, T, Drag, {{"Type:", L"Rectangular"}}},
    {"t_eraser_freehand", T_Eraser, T, Drag, {{"Type:", L"Freehand"}}},
    {"t_eraser_polyline", T_Eraser, T, Clicks, {{"Type:", L"Polyline"}}},
    {"t_eraser_savebox", T_Eraser, T, Hover, {{"Savebox", L"1"}}},
    {"t_eraser_range",
     T_Eraser,
     T,
     Drag,
     {{"Type:", L"Freehand"}, {"Frame Range", L"1"}}},
    {"r_eraser_normal", T_Eraser, R, Hover, {{"Type:", L"Normal"}}},
    {"r_eraser_rect", T_Eraser, R, Drag, {{"Type:", L"Rectangular"}}},
    {"r_eraser_freehand", T_Eraser, R, Drag, {{"Type:", L"Freehand"}}},
    {"r_eraser_polyline", T_Eraser, R, Clicks, {{"Type:", L"Polyline"}}},
    {"r_eraser_multiarc", T_Eraser, R, Clicks, {{"Type:", L"MultiArc"}}},
    {"r_eraser_range",
     T_Eraser,
     R,
     Drag,
     {{"Type:", L"Rectangular"}, {"Frame Range", L"1"}}},
    {"r_eraser_freehand_range",
     T_Eraser,
     R,
     Drag,
     {{"Type:", L"Freehand"}, {"Frame Range", L"1"}}},
    {"r_eraser_multiarc_range",
     T_Eraser,
     R,
     Clicks,
     {{"Type:", L"MultiArc"}, {"Frame Range", L"1"}}},
    {"v_tape", T_Tape, V, Drag, {{"Type", L"Normal"}}},
    {"v_tape_rect", T_Tape, V, Drag, {{"Type", L"Rectangular"}}},
    {"t_tape_normal",
     T_Tape,
     T,
     Clicks,
     {{"Type:", L"Normal"}, {"Frame Range", L"1"}}},
    {"t_tape_rect", T_Tape, T, Drag, {{"Type:", L"Rectangular"}}},
    {"t_tape_freehand", T_Tape, T, Drag, {{"Type:", L"Freehand"}}},
    {"t_tape_polyline", T_Tape, T, Clicks, {{"Type:", L"Polyline"}}},
    {"t_tape_range",
     T_Tape,
     T,
     Drag,
     {{"Type:", L"Rectangular"}, {"Frame Range", L"1"}}},
    {"v_rgb_rect", T_RGBPicker, V, Drag, {{"Type:", L"Rectangular"}}},
    {"v_rgb_freehand", T_RGBPicker, V, Drag, {{"Type:", L"Freehand"}}},
    {"v_rgb_polyline", T_RGBPicker, V, Clicks, {{"Type:", L"Polyline"}}},
    {"v_points_rect",
     T_ControlPointEditor,
     V,
     Drag,
     {{"Type:", L"Rectangular"}}},
    {"v_points_freehand",
     T_ControlPointEditor,
     V,
     Drag,
     {{"Type:", L"Freehand"}}},
    {"v_pinch", T_Pinch, V, Drag, {{"Manual", L"0"}}},
    {"v_pinch_manual", T_Pinch, V, Drag, {{"Manual", L"1"}}},
    {"v_pump", T_Pump, V, Drag, {}},
    {"v_magnet", T_Magnet, V, Drag, {}},
    {"v_bender", T_Bender, V, Drag, {}},
    {"v_iron", T_Iron, V, Drag, {}},
    {"v_cutter", T_Cutter, V, Hover, {}},
    {"t_finger", T_Finger, T, Drag, {}},
    {"t_finger_invert", T_Finger, T, Hover, {{"Invert", L"1"}}},
    {"t_tracker", T_Tracker, T, Drag, {}},
    {"r_hook", T_Hook, R, Drag, {}},
    {"v_rotate", T_Rotate, V, Drag, {}},
    {"v_zoom", T_Zoom, V, Drag, {}},
};

}  // namespace

//-----------------------------------------------------------------------------

namespace nexttoonz_test {

class ToolStates : public ToolDrawing,
                   public ::testing::WithParamInterface<State> {
protected:
  // the pictures of a case, as one line
  QByteArray m_all;
  int m_drawn = 0;
  void take(const std::string &name) {
    int drawn = 0;
    m_all += draw(name, &drawn) + ' ';
    m_drawn += drawn;
  }
  void checkAll(const std::string &name) {
    EXPECT_GT(m_drawn, 20) << name;
    pin(name, QCryptographicHash::hash(m_all, QCryptographicHash::Sha256)
                  .toHex()
                  .left(32));
    m_all.clear();
    m_drawn = 0;
  }
  // The picture with the effect's handles as they are, and with each of them
  // under the pointer in turn.
  void takeHandles(const std::string &name) {
    move(TPointD());
    take(name);
    const TPointD somewhere(12, 7);
    for (int id = 5000; id < 5018; ++id) {
      viewer().picked = [id](const TPointD &) { return id; };
      move(somewhere);
      take(name + "_" + std::to_string(id));
    }
    viewer().picked = nullptr;
    move(TPointD());
  }
};

TEST_P(ToolStates, Draws) {
  const State &state = GetParam();
  open(sceneFor(state.target));
  use(state.tool, state.target);
  if (HasFatalFailure()) return;
  app().tool.onImageChanged(imageFor(state.target));
  for (const auto &option : state.options) set(option.first, option.second);
  const std::string name = state.name;

  std::vector<TPointD> points = {TPointD(-90, -60), TPointD(-20, 30),
                                 TPointD(60, 40), TPointD(95, -35)};
  if (state.target == TTool::VectorImage && image()->getStrokeCount() > 0 &&
      (state.tool == std::string(T_Pinch) ||
       state.tool == std::string(T_Pump) || state.tool == std::string(T_Iron) ||
       state.tool == std::string(T_Tape) ||
       state.tool == std::string(T_Cutter)))
    points[0] = image()->getStroke(0)->getPoint(0.3);

  if (state.tool == std::string(T_ControlPointEditor))
    click(image()->getStroke(0)->getPoint(0.3));

  switch (state.gesture) {
  case Hover:
    move(points[1]);
    take(name + "_1");
    move(points[0]);
    take(name + "_2");
    break;
  case Drag:
    for (int round = 0; round < 2; ++round) {
      const TPointD by(13 * round, 9 * round);
      const std::string n = name + "_" + std::to_string(round);
      move(points[0] + by);
      take(n + "_before");
      down(points[0] + by);
      drag(points[1] + by);
      drag(points[2] + by);
      take(n + "_drag");
      drag(points[3] + by);
      up(points[3] + by);
      take(n + "_after");
    }
    break;
  case Clicks:
    for (int round = 0; round < state.rounds; ++round) {
      const std::string n =
          round ? name + "_round" + std::to_string(round) : name;
      for (std::size_t i = 0; i < points.size(); ++i) {
        click(points[i]);
        move(points[i] + TPointD(21, -17));
        take(n + "_" + std::to_string(i));
      }
      m_tool->leftButtonDoubleClick(points.back(), event(points.back()));
      take(n + "_end");
    }
    break;
  }
  checkAll(name);
  m_tool->onDeactivate();
}

INSTANTIATE_TEST_SUITE_P(, ToolStates, ::testing::ValuesIn(states),
                         [](const ::testing::TestParamInfo<State> &info) {
                           return std::string(info.param.name);
                         });

//-----------------------------------------------------------------------------

class ToolHandles : public ToolStates {};

// The handles of a selection: moved, turned, scaled, its centre moved.
TEST_F(ToolHandles, SelectionDrags) {
  open("vector_basic");
  use(T_Selection, TTool::VectorImage, 0.5);
  set("Type:", L"Rectangular");
  set("Mode:", L"Standard");
  const TRectD box  = image()->getBBox();
  const auto select = [&] {
    const TRectD around = box.enlarge(30);
    move(around.getP00());
    down(around.getP00());
    drag(around.getP11());
    up(around.getP11());
  };
  const TPointD middle = 0.5 * (box.getP00() + box.getP11());
  int n                = 0;
  for (const TPointD &from :
       {box.getP11(), box.getP00(), TPointD(box.x0, middle.y),
        TPointD(middle.x, box.y1), middle, box.getP11() + TPointD(30, 30),
        TPointD(box.x1 - 28, box.y0 - 30)}) {
    select();
    move(from);
    take("selection_handle_" + std::to_string(n));
    down(from);
    drag(from + TPointD(25, 14));
    drag(from + TPointD(40, 31));
    take("selection_handle_" + std::to_string(n) + "_drag");
    up(from + TPointD(40, 31));
    take("selection_handle_" + std::to_string(n++) + "_after");
  }
  checkAll("selection_handles");
}

TEST_F(ToolHandles, AnimateDrags) {
  open("pegbar_hierarchy");
  use(T_Edit, TTool::VectorImage, 0.5);
  for (const wchar_t *axis :
       {L"Position", L"Rotation", L"Scale", L"Shear", L"Center", L"All"}) {
    set("Active Axis", axis);
    const std::string name =
        "animate_drag_" + std::string(axis, axis + wcslen(axis));
    const std::vector<int> handles =
        axis == std::wstring(L"All")
            ? std::vector<int>{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12}
            : std::vector<int>{-1};
    for (int id : handles) {
      viewer().picked = [id](const TPointD &) { return id; };
      move(TPointD(30, 20));
      take(name + "_" + std::to_string(id));
      down(TPointD(30, 20));
      drag(TPointD(50, 35));
      take(name + "_" + std::to_string(id) + "_drag");
      up(TPointD(50, 35));
    }
    checkAll(name);
  }
}

TEST_F(ToolHandles, AnimatePicking) {
  open("pegbar_hierarchy");
  use(T_Edit, TTool::VectorImage);
  for (const wchar_t *axis :
       {L"Position", L"Rotation", L"Scale", L"Shear", L"Center", L"All"}) {
    set("Active Axis", axis);
    move(TPointD(300, 200));
    checkPicking("pick_animate_" + std::string(axis, axis + wcslen(axis)));
  }
}

// a camera that is not the current one, and an object of the table
TEST_F(ToolHandles, AnimateOthers) {
  open("pegbar_hierarchy");
  m_scene->getXsheet()->getStageObject(TStageObjectId::CameraId(1));
  use(T_Edit, TTool::VectorImage, 0.3);
  int n = 0;
  for (const TStageObjectId &id :
       {TStageObjectId::CameraId(0), TStageObjectId::CameraId(1),
        TStageObjectId::PegbarId(0), TStageObjectId::TableId}) {
    app().object.setObjectId(id);
    for (const wchar_t *axis : {L"Position", L"All"}) {
      set("Active Axis", axis);
      move(TPointD(30, 20));
      take("animate_other_" + std::to_string(n++));
    }
  }
  checkAll("animate_others");
}

TEST_F(ToolHandles, Skeleton) {
  for (const char *scene : {"pegbar_hierarchy", "stage_showcase"}) {
    open(scene);
    const int columns = m_scene->getXsheet()->getColumnCount();
    for (int c = 0; c < std::min(columns, 3); ++c) {
      if (!m_scene->getXsheet()->getCell(0, c).getSimpleLevel()) continue;
      app().column.setColumnIndex(c);
      app().object.setObjectId(TStageObjectId::ColumnId(c));
      app().level.setLevel(
          m_scene->getXsheet()->getCell(0, c).m_level.getPointer());
      use(T_Skeleton, TTool::VectorImage, 0.5);
      for (const wchar_t *mode :
           {L"Build Skeleton", L"Animate", L"Inverse Kinematics"}) {
        set("Mode:", mode);
        const std::string name = std::string("skeleton_") + scene + "_" +
                                 std::to_string(c) + "_" +
                                 std::string(mode, mode + wcslen(mode));
        move(TPointD(300, 200));
        take(name);
        checkPicking("pick_" + name);
        begin();
        viewer().picked = [this](const TPointD &p) { return select(p); };
        TMouseEvent e   = event(TPointD(320.5, 240.5));
        e.m_buttons     = TMouseEvent::NoButton;
        m_tool->mouseMove(TPointD(), e);
        end();
        viewer().picked = nullptr;
        take(name + "_over");
        checkAll(name);
      }
    }
  }
}

// The colours the RGB picker takes off the screen: what the viewer hands it,
// all of it or what is inside a stroke.
TEST_F(ToolHandles, PixelsOfTheScreen) {
  const TPixel32 left(200, 100, 50), right(20, 40, 60);
  begin();
  glPushAttrib(GL_SCISSOR_BIT | GL_COLOR_BUFFER_BIT);
  glEnable(GL_SCISSOR_TEST);
  for (const TPixel32 &color : {left, right}) {
    glScissor(color == left ? 0 : kSize.lx / 2, 0, kSize.lx / 2, kSize.ly);
    glClearColor(color.r / 255.0, color.g / 255.0, color.b / 255.0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
  }
  glPopAttrib();
  EXPECT_EQ(
      StylePicker::averageColor(viewer().readPixels(TRect(100, 50, 100, 50))),
      left);
  const int middle = kSize.lx / 2;
  EXPECT_EQ(StylePicker::averageColor(
                viewer().readPixels(TRect(middle - 10, 50, middle + 9, 59))),
            TPixel32(110, 70, 55));
  // a diamond on the right, in a rectangle that is half on the left
  std::vector<TThickPoint> corners;
  for (const TPointD &p : {TPointD(middle + 1, 200), TPointD(middle + 41, 160),
                           TPointD(middle + 81, 200), TPointD(middle + 41, 240),
                           TPointD(middle + 1, 200)}) {
    if (!corners.empty())
      corners.push_back(TThickPoint(0.5 * (TPointD(corners.back()) + p), 1));
    corners.push_back(TThickPoint(p, 1));
  }
  const TRect rect(middle - 80, 150, middle + 90, 250);
  EXPECT_EQ(StylePicker::averageColor(viewer().readPixels(rect), rect.getP00(),
                                      new TStroke(corners)),
            right);
  EXPECT_EQ(StylePicker::averageColor(viewer().readPixels(TRect())),
            TPixel32::Transparent);
  end();
}

// The hooks and the bubbles beside them, which are drawn in the pixels of the
// screen: on screens of other densities as well.
TEST_F(ToolHandles, HooksAndBubbles) {
  using namespace ToolUtils;
  open("vector_basic");
  use(T_Hook, TTool::VectorImage, 1);
  for (double ratio : {1.0, 1.25, 1.5, 2.0}) {
    viewer().devPixRatio = ratio;
    m_paint              = [&](TToolPainter &painter) {
      const double pixel = painter.pixelSize();
      double x           = -290;
      for (HookType type : {NormalHook, PassHookA, PassHookB, OtherLevelHook})
        for (int look = 0; look < 4; ++look, x += 37.3)
          drawHook(painter, TPointD(x, 200.4), type, look & 1, look & 2);
      std::vector<TRectD> others;
      drawBalloon(painter, TPointD(-250.3, 60.7), "B1", TPixel32(200, 220, 205),
                  TPoint(20, 20), pixel, false, &others);
      drawBalloon(painter, TPointD(-240, 60), "Linking 12B to Col 3/A",
                  TPixel32(100, 255, 100, 100), TPoint(20, 20), pixel, false,
                  &others);
      drawBalloon(painter, TPointD(20, 90), "col2", TPixel32(190, 190, 250),
                  TPoint(20, -15), pixel);
      drawBalloon(painter, TPointD(120, -90), "\xc3\xa9g\xe3\x81\x82",
                  TPixel32::Red, TPoint(-5, 13), pixel, false, &others);
    };
    take("hooks_" + std::to_string(int(100 * ratio)));
  }
  m_paint = nullptr;
  checkAll("hooks_and_bubbles");
}

TEST_F(ToolHandles, SkeletonDrags) {
  open("pegbar_hierarchy");
  use(T_Skeleton, TTool::VectorImage, 0.5);
  for (const wchar_t *mode :
       {L"Build Skeleton", L"Animate", L"Inverse Kinematics"}) {
    set("Mode:", mode);
    for (int id = 0; id < 12; ++id) {
      const std::string name = "skeleton_drag_" +
                               std::string(mode, mode + wcslen(mode)) + "_" +
                               std::to_string(id);
      viewer().picked        = [id](const TPointD &) { return id; };
      move(TPointD(30, 20));
      down(TPointD(30, 20));
      drag(TPointD(50, 35));
      take(name);
      up(TPointD(50, 35));
      take(name + "_after");
    }
    checkAll("skeleton_drag_" + std::string(mode, mode + wcslen(mode)));
  }
}

TEST_F(ToolHandles, Plastic) {
  open("plastic_basic");
  app().column.setColumnIndex(1);
  app().object.setObjectId(TStageObjectId::ColumnId(1));
  app().level.setLevel(
      m_scene->getXsheet()->getCell(0, 1).m_level.getPointer());
  use(T_Plastic, TTool::MeshImage, 0.6);
  app().tool.onImageChanged(TImage::MESH);
  for (const wchar_t *mode :
       {L"Animate", L"Build Skeleton", L"Paint Rigid", L"Edit Mesh"}) {
    set("mode", mode);
    const std::string name =
        "plastic_" + std::string(mode, mode + wcslen(mode));
    int n = 0;
    for (const TPointD &p :
         {TPointD(1.7, 3.3), TPointD(-100, 3.3), TPointD(60, 0), TPointD(0, 55),
          TPointD(-211.2, 3.3), TPointD(150, 30)}) {
      move(p);
      take(name + "_" + std::to_string(n) + "_over");
      down(p);
      drag(p + TPointD(20, 12));
      take(name + "_" + std::to_string(n) + "_drag");
      up(p + TPointD(20, 12));
      take(name + "_" + std::to_string(n++) + "_after");
    }
    checkAll(name);
  }
}

//-----------------------------------------------------------------------------

// The handles of the effects of the reference project's scenes, each kind of
// effect once, and of the ones on a grid of its own (spin and radial blur).
TEST_F(ToolHandles, Effects) {
  std::set<std::string> done;
  for (const char *scene :
       {"fx_sweep_std_a", "fx_sweep_std_b", "fx_sweep_std_c", "fx_sweep_std_d",
        "fx_sweep_std_e", "fx_sweep_base_a", "fx_sweep_ino_a", "fx_sweep_ino_b",
        "fx_sweep_ino_c", "fx_sweep_iwa_a", "fx_sweep_iwa_b", "fx_sweep_rand_a",
        "particles_basic", "shader_fx"}) {
    open(scene);
    use(T_Edit, TTool::VectorImage, 0.5);
    set("Active Axis", L"Position");
    std::set<TFx *> all;
    m_scene->getXsheet()->getFxDag()->getInternalFxs()->getFxs(all);
    for (int c = 0; c < m_scene->getXsheet()->getColumnCount(); ++c)
      if (TXshColumn *column = m_scene->getXsheet()->getColumn(c))
        if (TZeraryColumnFx *fx =
                dynamic_cast<TZeraryColumnFx *>(column->getFx()))
          all.insert(fx);
    std::map<std::string, TFx *> byKind;
    for (TFx *fx : all) {
      auto *zerary = dynamic_cast<TZeraryColumnFx *>(fx);
      TFx *inner   = zerary ? zerary->getZeraryFx() : fx;
      if (inner) byKind.insert({inner->getFxType(), fx});
    }
    for (const auto &kind : byKind) {
      if (done.count(kind.first)) continue;
      auto *zerary              = dynamic_cast<TZeraryColumnFx *>(kind.second);
      TFx *inner                = zerary ? zerary->getZeraryFx() : kind.second;
      TParamUIConcept *concepts = nullptr;
      int count                 = 0;
      inner->getParamUIs(concepts, count);
      delete[] concepts;
      if (count == 0) continue;
      done.insert(kind.first);
      // the handles are those of the current column's object
      const int column = kind.second->getReferenceColumnIndex();
      if (column >= 0) {
        app().column.setColumnIndex(column);
        app().object.setObjectId(TStageObjectId::ColumnId(column));
      }
      app().fx.setFx(kind.second);
      takeHandles("fx_" + kind.first);
      checkAll("fx_" + kind.first);
      checkPicking("pick_fx_" + kind.first, 10);
      app().fx.setFx(nullptr);
    }
  }
  EXPECT_GT(done.size(), 20u);
}

//-----------------------------------------------------------------------------

TEST_F(ToolHandles, Assistants) {
  for (const auto &type : TMetaObject::getRegistry()) {
    const std::string kind = type.first.str();
    if (kind != type.second->name.str()) continue;  // an alias
    open("vector_basic");
    auto *level = dynamic_cast<TXshSimpleLevel *>(
        m_scene->createNewLevel(META_XSHLEVEL, L"guides"));
    ASSERT_TRUE(level);
    TMetaImage *image = new TMetaImage();
    TImageP keep(image);
    TMetaObjectP object(new TMetaObject(type.first));
    object->setDefaults();
    {
      TMetaImage::Writer writer(*image);
      writer->push_back(object);
    }
    level->setFrame(TFrameId(1), image);
    m_scene->getXsheet()->setCell(0, 1, TXshCell(level, TFrameId(1)));

    use(T_Brush, TTool::VectorImage, 0.6);
    TPointD at(40, 25);
    m_paint = [&](TToolPainter &painter) {
      painter.concat(viewer().view * m_tool->getMatrix());
      viewer().pixelSize = painter.pixelSize();
      TAssistant::scanAssistants(m_tool, &at, 1, nullptr, &painter, false, true,
                                 true, nullptr);
      TReplicator::PointList points(1, at);
      TReplicator::scanReplicators(m_tool, &points, nullptr, &painter, true,
                                   false, true, true, nullptr);
    };
    take("assistant_" + kind);
    at = TPointD(-110, 60);
    take("assistant_" + kind + "_2");
    m_paint = nullptr;

    app().column.setColumnIndex(1);
    app().object.setObjectId(TStageObjectId::ColumnId(1));
    app().level.setLevel(level);
    use(T_EditAssistants, TTool::MetaImage, 0.6);
    app().tool.onImageChanged(TImage::META);
    app().tool.setTool(T_EditAssistants);
    if (auto *base = object->getHandler<TAssistantBase>()) {
      const TPointD base0 = base->getBasePoint().position;
      move(base0);
      take("assistant_" + kind + "_edit");
      down(base0);
      drag(base0 + TPointD(10, 15));
      take("assistant_" + kind + "_drag");
      up(base0 + TPointD(10, 15));
    }
    checkAll("assistant_" + kind);
  }
}

}  // namespace nexttoonz_test
