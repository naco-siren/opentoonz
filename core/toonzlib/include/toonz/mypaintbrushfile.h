#pragma once

#ifndef MYPAINTBRUSHFILE_H
#define MYPAINTBRUSHFILE_H

#include "tcommon.h"

#include <string>
#include <utility>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//! What a MyPaint brush file (.myb, version 3: JSON) says, read without
//! json-c, for the iPad's libmypaint, which is compiled without it
//! (mypaint::Brush::fromFile()). It takes from a file what
//! mypaint_brush_from_string() takes; test_mypaint_file.cpp compares the two
//! over the brushes there are.
struct DVAPI MyPaintBrushFile {
  struct Input {
    std::string key;  //!< as "pressure"
    std::vector<std::pair<float, float>> points;
  };
  struct Setting {
    std::string key;  //!< as "radius_logarithmic"
    float baseValue = 0;
    std::vector<Input> inputs;
  };
  //! In the file's order, with the names it gives, known or not. (At an
  //! input it does not know, libmypaint leaves out the setting's others too.)
  std::vector<Setting> settings;

  //! False when \p text is not such a file, or has no setting with both a
  //! base value and inputs. A setting without a base value is left out.
  bool read(const std::string &text);
};

#endif
