// The brush of the builds without libmypaint (mypainttable.h), in a program
// that has libmypaint too: under another name, for test_mypaint_file.cpp.

#define mypaint mypaint_without_library
#include "toonz/mypainttable.h"

std::vector<float> valuesWithoutLibmypaint(const std::string &text,
                                           bool &read) {
  mypaint_without_library::Brush brush;
  read = brush.fromString(text);
  std::vector<float> values;
  for (int i = 0; i < MYPAINT_BRUSH_SETTINGS_COUNT; ++i)
    values.push_back(brush.getBaseValue(MyPaintBrushSetting(i)));
  return values;
}
