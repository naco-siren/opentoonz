#pragma once

#ifndef LUT3D_H
#define LUT3D_H

// The table of colours that makes a monitor show the right ones (the
// preference "Color Calibration using 3D Look-up Table"): its two file
// formats and what it does to a colour or to a window's picture (step 8 of
// doc/nexttoonz_phase3_canvas.md). Which file goes with which monitor, and
// doing it to a window on the graphics card, are the shell's.

#include "tfilepath.h"
#include "tpixel.h"
#include "traster.h"

#include <iosfwd>
#include <string>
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

class DVAPI Lut3d {
  int m_meshSize = 0;
  std::vector<float> m_data;
  float m_domainMin[3] = {0, 0, 0};
  float m_domainMax[3] = {1, 1, 1};

  class Reader;

public:
  //! Reads a .cube or a .3dl file. If it cannot, \p error says why, for the
  //! user, and the table is as it was.
  bool load(const TFilePath &path, std::wstring &error);
  bool readCube(std::istream &file, std::wstring &error);
  bool read3dl(std::istream &file, std::wstring &error);

  bool isEmpty() const { return m_data.empty(); }

  //! Points per axis.
  int meshSize() const { return m_meshSize; }
  //! Red, green and blue of every point, the red axis the fastest.
  const float *data() const { return m_data.empty() ? nullptr : &m_data[0]; }
  //! The colours (red, green, blue) at both ends of the axes.
  const float *domainMin() const { return m_domainMin; }
  const float *domainMax() const { return m_domainMax; }

  //! From and to 0-1. An empty table leaves colours alone.
  void convert(float &r, float &g, float &b) const;
  void convert(TPixel32 &color) const;
  //! Every pixel of a window's (opaque) picture.
  void convert(const TRaster32P &picture) const;
};

#endif  // LUT3D_H
