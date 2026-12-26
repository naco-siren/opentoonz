#pragma once

#ifndef TOOL_STATES_H
#define TOOL_STATES_H

// Every tool in the modes that draw something of their own, before, during and
// after a drag: for the pictures of ../tnztools_gl and the drawing calls of
// test_tool_records.cpp.

#include "tools/tool.h"
#include "tools/toolcommandids.h"
#include "tstroke.h"
#include "tvectorimage.h"

#include <ostream>
#include <string>
#include <utility>
#include <vector>

namespace nexttoonz_test {

enum Gesture { Drag, Clicks, Hover };

struct State {
  const char *name;
  const char *tool;
  TTool::ToolTargetType target;
  Gesture gesture;
  std::vector<std::pair<std::string, std::wstring>> options;
  int rounds = 1;  // of Clicks
};

// (for the names of the tests, which GoogleTest makes of the parameter)
inline std::ostream &operator<<(std::ostream &out, const State &state) {
  return out << state.name;
}

inline const char *sceneFor(TTool::ToolTargetType target) {
  return target == TTool::VectorImage  ? "vector_basic"
         : target == TTool::ToonzImage ? "toonz_raster_basic"
                                       : "raster_png_basic";
}

inline TImage::Type imageFor(TTool::ToolTargetType target) {
  return target == TTool::VectorImage  ? TImage::VECTOR
         : target == TTool::ToonzImage ? TImage::TOONZ_RASTER
                                       : TImage::RASTER;
}

const TTool::ToolTargetType V = TTool::VectorImage, T = TTool::ToonzImage,
                            R = TTool::RasterImage;

// what registers with the option bars (tnztoolsqt): not in every program
inline bool needsQt(const State &state) {
  return state.tool == std::string(T_Type);
}

inline const std::vector<State> states = {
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

//-----------------------------------------------------------------------------

//! Moves the pointer as \p state says; test.take() is called for each picture.
template <class Test>
void goThrough(Test &test, const State &state, const TVectorImageP &image) {
  const std::string name = state.name;

  std::vector<TPointD> points = {TPointD(-90, -60), TPointD(-20, 30),
                                 TPointD(60, 40), TPointD(95, -35)};
  if (state.target == TTool::VectorImage && image->getStrokeCount() > 0 &&
      (state.tool == std::string(T_Pinch) ||
       state.tool == std::string(T_Pump) || state.tool == std::string(T_Iron) ||
       state.tool == std::string(T_Tape) ||
       state.tool == std::string(T_Cutter)))
    points[0] = image->getStroke(0)->getPoint(0.3);

  if (state.tool == std::string(T_ControlPointEditor))
    test.click(image->getStroke(0)->getPoint(0.3));

  switch (state.gesture) {
  case Hover:
    test.move(points[1]);
    test.take(name + "_1");
    test.move(points[0]);
    test.take(name + "_2");
    break;
  case Drag:
    for (int round = 0; round < 2; ++round) {
      const TPointD by(13 * round, 9 * round);
      const std::string n = name + "_" + std::to_string(round);
      test.move(points[0] + by);
      test.take(n + "_before");
      test.down(points[0] + by);
      test.drag(points[1] + by);
      test.drag(points[2] + by);
      test.take(n + "_drag");
      test.drag(points[3] + by);
      test.up(points[3] + by);
      test.take(n + "_after");
    }
    break;
  case Clicks:
    for (int round = 0; round < state.rounds; ++round) {
      const std::string n =
          round ? name + "_round" + std::to_string(round) : name;
      for (std::size_t i = 0; i < points.size(); ++i) {
        test.click(points[i]);
        test.move(points[i] + TPointD(21, -17));
        test.take(n + "_" + std::to_string(i));
      }
      test.doubleClick(points.back());
      test.take(n + "_end");
    }
    break;
  }
}

}  // namespace nexttoonz_test

#endif
