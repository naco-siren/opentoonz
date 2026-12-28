#import "nttools.h"

#include "tools/toolcommandids.h"

const std::vector<NTTool> &ntTools() {
  static const std::vector<NTTool> tools = {
      {@"Selection Tool", T_Selection, @"s", @"selection", false},
      {@"Brush Tool", T_Brush, @"b", @"brush", true},
      {@"Geometric Tool", T_Geometric, @"g", @"geometric", false},
      {@"Fill Tool", T_Fill, @"f", @"fill", false},
      {@"Paint Brush Tool", T_PaintBrush, @"", @"paintbrush", false},
      {@"Eraser Tool", T_Eraser, @"e", @"eraser", true},
      {@"Tape Tool", T_Tape, @"t", @"tape", false},
      {@"Finger Tool", T_Finger, @"", @"finger", false},
      {@"Style Picker Tool", T_StylePicker, @"i", @"stylepicker", true},
      {@"RGB Picker Tool", T_RGBPicker, @"I", @"rgbpicker", false},
      {@"Control Point Editor Tool", T_ControlPointEditor, @"c", @"controlpointeditor", true},
      {@"Pinch Tool", T_Pinch, @"m", @"pinch", false},
      {@"Pump Tool", T_Pump, @"", @"pump", false},
      {@"Magnet Tool", T_Magnet, @"", @"magnet", false},
      {@"Bender Tool", T_Bender, @"", @"bender", false},
      {@"Iron Tool", T_Iron, @"", @"iron", false},
      {@"Cutter Tool", T_Cutter, @"", @"cutter", false},
      {@"Zoom Tool", T_Zoom, @"z", @"zoom", true},
      {@"Rotate Tool", T_Rotate, @"r", @"rotate", false},
      {@"Hand Tool", T_Hand, @"h", @"hand", false}};
  return tools;
}

const NTTool *ntTool(const std::string &name) {
  for (const NTTool &tool : ntTools())
    if (name == tool.name) return &tool;
  return nullptr;
}
