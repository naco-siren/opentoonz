#pragma once

#ifndef MYPAINTTABLE_H
#define MYPAINTTABLE_H

// mypaint.h without libmypaint (decision Q18-F of doc/nexttoonz_core_noqt.md,
// provisionally (b): libmypaint is not built for the iPad): the brush
// settings and inputs from the table generated from the desktop's libmypaint
// (mypaint_table.inc, tools/mypaint/gen_mypaint_table.sh), and a brush that
// holds base values only, read from .myb files by mypaintbrushfile.h. It does
// not paint (strokeTo() leaves the surface as it is; paints()), so the
// full-colour brush, which paints with libmypaint whatever the style, draws
// nothing: MyPaint styles load, save and render
// (their strokes are drawn by another style) as on the desktop.
// Chosen by NEXTTOONZ_MYPAINT_TABLE.

#include <string>

#include "mypaintbrushfile.h"
#include "mypaint_table_enums.h"

// the states the tools set
typedef enum {
  MYPAINT_BRUSH_STATE_X,
  MYPAINT_BRUSH_STATE_Y,
  MYPAINT_BRUSH_STATE_ACTUAL_X,
  MYPAINT_BRUSH_STATE_ACTUAL_Y
} MyPaintBrushState;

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

struct Dab {
  float x = 0, y = 0, radius = 0;
  float colorR = 0, colorG = 0, colorB = 0;
  float opaque = 1, hardness = 0.5f, alphaEraser = 1;
  float aspectRatio = 1, angle = 0;
  float lockAlpha = 0, colorize = 0;

  Dab() {}
  Dab(float x, float y, float radius, float colorR = 0, float colorG = 0,
      float colorB = 0, float opaque = 1, float hardness = 0.5f,
      float alphaEraser = 1, float aspectRatio = 1, float angle = 0,
      float lockAlpha = 0, float colorize = 0)
      : x(x)
      , y(y)
      , radius(radius)
      , colorR(colorR)
      , colorG(colorG)
      , colorB(colorB)
      , opaque(opaque)
      , hardness(hardness)
      , alphaEraser(alphaEraser)
      , aspectRatio(aspectRatio)
      , angle(angle)
      , lockAlpha(lockAlpha)
      , colorize(colorize) {}
  void clamp() {}
  Dab getClamped() const { return *this; }
};

class Surface {
public:
  virtual ~Surface() {}
  virtual bool getColor(float x, float y, float radius, float &colorR,
                        float &colorG, float &colorB, float &colorA) = 0;
  virtual bool drawDab(const Dab &dab)                               = 0;
};

// A brush's base values; what libmypaint's brush also has (mappings, state)
// is not kept.
class Brush {
  float m_base[MYPAINT_BRUSH_SETTINGS_COUNT];

public:
  Brush() { fromDefaults(); }

  //! Whether strokeTo() paints: not without libmypaint.
  static bool paints() { return false; }

  void reset() {}
  void newStroke() {}
  int strokeTo(Surface &, float, float, float, float, float, double) {
    return 0;
  }
  void setState(MyPaintBrushState, float) {}
  void setMappingN(MyPaintBrushSetting, MyPaintBrushInput, int) {}
  void setMappingPoint(MyPaintBrushSetting, MyPaintBrushInput, int, float,
                       float) {}

  void fromDefaults() {
    for (int i = 0; i < MYPAINT_BRUSH_SETTINGS_COUNT; ++i)
      m_base[i] = Setting::byId((MyPaintBrushSetting)i).def;
  }

  void fromBrush(const Brush &other) { *this = other; }

  bool fromString(const std::string &text) {
    MyPaintBrushFile file;
    const bool read = file.read(text);
    for (const MyPaintBrushFile::Setting &setting : file.settings)
      if (const Setting *known = Setting::findByKey(setting.key))
        setBaseValue(known->id, setting.baseValue);
    return read;
  }

  void setBaseValue(MyPaintBrushSetting id, float value) { m_base[id] = value; }
  float getBaseValue(MyPaintBrushSetting id) const { return m_base[id]; }
};

}  // namespace mypaint

#endif
