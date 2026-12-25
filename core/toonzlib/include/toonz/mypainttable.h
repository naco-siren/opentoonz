#pragma once

#ifndef MYPAINTTABLE_H
#define MYPAINTTABLE_H

// mypaint.h without libmypaint (decision Q18-F of doc/nexttoonz_core_noqt.md,
// provisionally (b): libmypaint is not built for the iPad): the brush
// settings and inputs from the table generated from the desktop's libmypaint
// (mypaint_table.inc, tools/mypaint/gen_mypaint_table.sh), and a brush that
// holds base values only. It cannot read .myb files (Brush::readsFiles()),
// nor paint (no Surface, no strokeTo): MyPaint styles load, save and render
// (their strokes are drawn by another style) as on the desktop, and a style
// keeps the values its palette gave it as they are (TMyPaintBrushStyle).
// Chosen by NEXTTOONZ_MYPAINT_TABLE.

#include <string>

#include "mypaint_table_enums.h"

namespace mypaint {

class Setting final {
public:
  MyPaintBrushSetting id;
  std::string key;
  std::string name;
  std::string tooltip;
  bool constant;
  float min;
  float def;
  float max;

private:
  Setting() : id(), constant(), min(), def(), max() {}
  Setting(const Setting &) : id(), constant(), min(), def(), max() {}

public:
  static const Setting *all() {
    static Setting settings[MYPAINT_BRUSH_SETTINGS_COUNT];
    static bool initialized = [] {
      int i = 0;
#define MYPAINT_TABLE_SETTING(k, n, t, c, mi, d, ma)                          \
  settings[i].id = (MyPaintBrushSetting)i;                                     \
  settings[i].key = k, settings[i].name = n, settings[i].tooltip = t;          \
  settings[i].constant = c, settings[i].min = mi, settings[i].def = d,         \
  settings[i].max = ma;                                                        \
  ++i;
#define MYPAINT_TABLE_INPUT(k, n, t, hmi, smi, no, sma, hma)
#include "mypaint_table.inc"
#undef MYPAINT_TABLE_SETTING
#undef MYPAINT_TABLE_INPUT
      return i == MYPAINT_BRUSH_SETTINGS_COUNT;
    }();
    (void)initialized;
    return settings;
  }

  static const Setting &byId(MyPaintBrushSetting id) { return all()[id]; }

  static const Setting *findByKey(const std::string &key) {
    const Setting *settings = all();
    for (int i = 0; i < MYPAINT_BRUSH_SETTINGS_COUNT; ++i)
      if (settings[i].key == key) return &settings[i];
    return 0;
  }
};

class Input final {
public:
  MyPaintBrushInput id;
  std::string key;
  std::string name;
  std::string tooltip;
  float hardMin;
  float softMin;
  float normal;
  float softMax;
  float hardMax;

private:
  Input() : id(), hardMin(), softMin(), normal(), softMax(), hardMax() {}
  Input(const Input &)
      : id(), hardMin(), softMin(), normal(), softMax(), hardMax() {}

public:
  static const Input *all() {
    static Input inputs[MYPAINT_BRUSH_INPUTS_COUNT];
    static bool initialized = [] {
      int i = 0;
#define MYPAINT_TABLE_SETTING(k, n, t, c, mi, d, ma)
#define MYPAINT_TABLE_INPUT(k, n, t, hmi, smi, no, sma, hma)                  \
  inputs[i].id = (MyPaintBrushInput)i;                                         \
  inputs[i].key = k, inputs[i].name = n, inputs[i].tooltip = t;                \
  inputs[i].hardMin = hmi, inputs[i].softMin = smi, inputs[i].normal = no,     \
  inputs[i].softMax = sma, inputs[i].hardMax = hma;                            \
  ++i;
#include "mypaint_table.inc"
#undef MYPAINT_TABLE_SETTING
#undef MYPAINT_TABLE_INPUT
      return i == MYPAINT_BRUSH_INPUTS_COUNT;
    }();
    (void)initialized;
    return inputs;
  }

  static const Input &byId(MyPaintBrushInput id) { return all()[id]; }

  static const Input *findByKey(const std::string &key) {
    const Input *inputs = all();
    for (int i = 0; i < MYPAINT_BRUSH_INPUTS_COUNT; ++i)
      if (inputs[i].key == key) return &inputs[i];
    return 0;
  }
};

// A brush's base values; what libmypaint's brush also has (mappings, state)
// is not kept.
class Brush {
  float m_base[MYPAINT_BRUSH_SETTINGS_COUNT];

public:
  Brush() { fromDefaults(); }

  //! Whether .myb files are read (fromString()): not without libmypaint.
  static bool readsFiles() { return false; }

  void fromDefaults() {
    for (int i = 0; i < MYPAINT_BRUSH_SETTINGS_COUNT; ++i)
      m_base[i] = Setting::byId((MyPaintBrushSetting)i).def;
  }

  void fromBrush(const Brush &other) { *this = other; }

  bool fromString(const std::string &) { return false; }

  void setBaseValue(MyPaintBrushSetting id, float value) { m_base[id] = value; }
  float getBaseValue(MyPaintBrushSetting id) const { return m_base[id]; }
};

}  // namespace mypaint

#endif
