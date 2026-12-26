// The parsers and the arithmetic of toonzqt/lutcalibrator.cpp, without Qt
// since step 8 of doc/nexttoonz_phase3_canvas.md.

#include "toonz/viewer/lut3d.h"

#include "tconvert.h"
#include "tfilepath_io.h"
#include "ttranslatabletext.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <istream>

namespace {

const int kMaxMeshSize = 129;

typedef std::vector<std::string> Fields;

bool parseFloat(const std::string &text, float &value) {
  bool ok = false;
  value   = (float)toDoubleAsQString(text, &ok);
  return ok && std::isfinite(value);
}

bool parseFloats(const Fields &fields, size_t first, int count, float *values) {
  if (fields.size() != first + count) return false;
  for (int i = 0; i < count; ++i)
    if (!parseFloat(fields[first + i], values[i])) return false;
  return true;
}

float clamp01(float value) {
  return value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
}

float lerp(float a, float b, float ratio) {
  return a * (1.0f - ratio) + b * ratio;
}

std::string upper(std::string s) {
  for (char &c : s) c = (char)std::toupper((unsigned char)c);
  return s;
}

#define LUT_TEXT(text) uiText("QObject", QT_TRANSLATE_NOOP("QObject", text))

}  // namespace

//=============================================================================
// Lut3d::Reader
//-----------------------------------------------------------------------------

// A text file line by line, and the table that is made of it.
class Lut3d::Reader {
  std::istream &m_file;
  std::wstring &m_error;
  int m_lineNumber = 0;

public:
  Lut3d lut;
  std::string line;  // trimmed
  Fields fields;     // its words

  Reader(std::istream &file, std::wstring &error)
      : m_file(file), m_error(error) {}

  // The next line that is neither empty nor a comment.
  bool next() {
    while (std::getline(m_file, line)) {
      if (++m_lineNumber == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0)
        line.erase(0, 3);
      fields.clear();
      const char *const spaces = " \t\r\n\v\f";
      const size_t begin       = line.find_first_not_of(spaces);
      if (begin == std::string::npos || line[begin] == '#') continue;
      line = line.substr(begin, line.find_last_not_of(spaces) + 1 - begin);
      for (size_t i = 0; i != std::string::npos;) {
        const size_t end = line.find_first_of(spaces, i);
        fields.push_back(line.substr(i, end - i));
        i = line.find_first_not_of(spaces, end);
      }
      return true;
    }
    return false;
  }

  bool fail(const std::wstring &message) {
    m_error = message;
    return false;
  }
  bool failAtLine(const std::wstring &message) {
    return fail(withArgs(LUT_TEXT("Line %1: %2"),
                         {std::to_wstring(m_lineNumber), message}));
  }

  size_t entryCount() const {
    return (size_t)lut.m_meshSize * lut.m_meshSize * lut.m_meshSize;
  }

  bool cube();
  bool threeDl();
};

//-----------------------------------------------------------------------------

bool Lut3d::Reader::threeDl() {
  if (!next() || line != "3DMESH")
    return failAtLine(LUT_TEXT("Expected the 3DMESH keyword."));

  if (!next()) return fail(LUT_TEXT("The Mesh header is missing."));
  bool inputOk = false, outputOk = false;
  const bool three   = fields.size() == 3;
  const int inDepth  = three ? toIntAsQString(fields[1], &inputOk) : 0;
  const int outDepth = three ? toIntAsQString(fields[2], &outputOk) : 0;
  if (!three || fields[0] != "Mesh" || !inputOk || !outputOk || inDepth < 0 ||
      inDepth > 7 || outDepth < 1 || outDepth > 30)
    return failAtLine(
        LUT_TEXT("Expected Mesh [input bit depth] [output bit depth]."));
  const int size = lut.m_meshSize = (1 << inDepth) + 1;

  if (!next()) return fail(LUT_TEXT("The input grid line is missing."));
  if ((int)fields.size() != size)
    return failAtLine(LUT_TEXT("The input grid has the wrong size."));

  lut.m_data.resize(entryCount() * 3);
  const float maxValue = std::ldexp(1.0f, outDepth) - 1.0f;

  size_t entry = 0;  // the blue axis is the fastest here
  for (int r = 0; r < size; ++r)
    for (int g = 0; g < size; ++g)
      for (int b = 0; b < size; ++b, ++entry) {
        if (!next())
          return fail(withArgs(
              LUT_TEXT("The LUT contains %1 entries; expected %2."),
              {std::to_wstring(entry), std::to_wstring(entryCount())}));
        float *to = &lut.m_data[(((size_t)b * size + g) * size + r) * 3];
        bool ok   = fields.size() == 3;
        for (int c = 0; ok && c < 3; ++c)
          to[c] = (float)toIntAsQString(fields[c], &ok) / maxValue;
        if (!ok)
          return failAtLine(LUT_TEXT("Expected three integer color values."));
      }
  return true;
}

//-----------------------------------------------------------------------------

bool Lut3d::Reader::cube() {
  std::vector<float> &data = lut.m_data;
  bool hasDomain = false, hasRange = false;

  while (next()) {
    float number;
    if (parseFloat(fields[0], number)) {
      if (!lut.m_meshSize)
        return failAtLine(LUT_TEXT("LUT_3D_SIZE must precede LUT data."));
      float values[3];
      if (!parseFloats(fields, 0, 3, values))
        return failAtLine(LUT_TEXT("Expected three floating-point values."));
      data.insert(data.end(), values, values + 3);
      if (data.size() > entryCount() * 3)
        return fail(LUT_TEXT("The .cube file contains too many LUT entries."));
      continue;
    }

    if (!data.empty())
      return failAtLine(LUT_TEXT("Only color triples may follow LUT data."));

    const std::string keyword = upper(fields[0]);
    if (keyword == "TITLE") {
      continue;
    } else if (keyword == "LUT_1D_SIZE" || keyword == "LUT_1D_INPUT_RANGE") {
      return failAtLine(
          LUT_TEXT("1D and shaper .cube LUTs are not supported."));
    } else if (keyword == "LUT_2D_SIZE") {
      return failAtLine(LUT_TEXT("2D .cube LUTs are not supported."));
    } else if (keyword == "LUT_3D_SIZE") {
      bool ok        = false;
      const int size = fields.size() == 2 ? toIntAsQString(fields[1], &ok) : 0;
      if (!ok || size < 2 || size > kMaxMeshSize || lut.m_meshSize)
        return failAtLine(withArgs(
            LUT_TEXT("LUT_3D_SIZE must be a single value from 2 to %1."),
            {std::to_wstring(kMaxMeshSize)}));
      lut.m_meshSize = size;
      data.reserve(entryCount() * 3);
    } else if (keyword == "DOMAIN_MIN" || keyword == "DOMAIN_MAX") {
      float values[3];
      if (hasRange || !parseFloats(fields, 1, 3, values))
        return failAtLine(withArgs(
            LUT_TEXT("%1 must contain three floating-point values and may "
                     "not be combined with LUT_3D_INPUT_RANGE."),
            {::to_wstring(keyword)}));
      std::copy(values, values + 3,
                keyword == "DOMAIN_MIN" ? lut.m_domainMin : lut.m_domainMax);
      hasDomain = true;
    } else if (keyword == "LUT_3D_INPUT_RANGE") {
      float values[2];
      if (hasDomain || !parseFloats(fields, 1, 2, values))
        return failAtLine(
            LUT_TEXT("LUT_3D_INPUT_RANGE must contain two floating-point "
                     "values and may not be combined with DOMAIN_MIN/MAX."));
      std::fill(lut.m_domainMin, lut.m_domainMin + 3, values[0]);
      std::fill(lut.m_domainMax, lut.m_domainMax + 3, values[1]);
      hasRange = true;
    } else
      return failAtLine(withArgs(LUT_TEXT("Unsupported .cube header: %1"),
                                 {::to_wstring(line)}));
  }

  if (!lut.m_meshSize)
    return fail(LUT_TEXT("The .cube file does not contain LUT_3D_SIZE."));
  if (data.size() != entryCount() * 3)
    return fail(withArgs(
        LUT_TEXT("The .cube file contains %1 entries; expected %2."),
        {std::to_wstring(data.size() / 3), std::to_wstring(entryCount())}));
  for (int c = 0; c < 3; ++c)
    if (lut.m_domainMin[c] >= lut.m_domainMax[c])
      return fail(
          LUT_TEXT("Each .cube input-domain minimum must be less than "
                   "its maximum."));
  return true;
}

//=============================================================================
// Lut3d
//-----------------------------------------------------------------------------

bool Lut3d::readCube(std::istream &file, std::wstring &error) {
  Reader reader(file, error);
  if (!reader.cube()) return false;
  *this = std::move(reader.lut);
  return true;
}

//-----------------------------------------------------------------------------

bool Lut3d::read3dl(std::istream &file, std::wstring &error) {
  Reader reader(file, error);
  if (!reader.threeDl()) return false;
  *this = std::move(reader.lut);
  return true;
}

//-----------------------------------------------------------------------------

bool Lut3d::load(const TFilePath &path, std::wstring &error) {
  Tifstream file(path);
  if (!file) {
    error = LUT_TEXT("Failed to Open 3D LUT File.");
    return false;
  }
  const std::string type = upper(path.getUndottedType());
  std::wstring why       = LUT_TEXT("Supported file types are .3dl and .cube.");
  if (type == "CUBE" ? readCube(file, why)
                     : type == "3DL" && read3dl(file, why))
    return true;
  error = withArgs(LUT_TEXT("Failed to Load 3D LUT File.\n%1"), {why});
  return false;
}

//-----------------------------------------------------------------------------

void Lut3d::convert(float &r, float &g, float &b) const {
  if (isEmpty()) return;

  const float raw[3] = {r, g, b};
  size_t index[3][2];  // of the points around the colour
  float ratio[3];
  size_t step = 3;
  for (int c = 0; c < 3; ++c, step *= m_meshSize) {
    const float val =
        clamp01((raw[c] - m_domainMin[c]) / (m_domainMax[c] - m_domainMin[c])) *
        (float)(m_meshSize - 1);
    const int below = (int)val;
    index[c][0]     = step * below;
    index[c][1]     = step * std::min(below + 1, m_meshSize - 1);
    ratio[c]        = val - (float)below;
  }

  float result[3];
  for (int c = 0; c < 3; ++c) {
    const float *data = &m_data[c];
    float red[2];
    for (int i = 0; i < 2; ++i) {
      float green[2];
      for (int j = 0; j < 2; ++j) {
        const float *at = data + index[0][i] + index[1][j];
        green[j]        = lerp(at[index[2][0]], at[index[2][1]], ratio[2]);
      }
      red[i] = lerp(green[0], green[1], ratio[1]);
    }
    // a table for HDR has values beyond; a window clips them too
    result[c] = clamp01(lerp(red[0], red[1], ratio[0]));
  }
  r = result[0], g = result[1], b = result[2];
}

//-----------------------------------------------------------------------------

void Lut3d::convert(TPixel32 &color) const {
  if (isEmpty()) return;
  float r = (float)color.r / 255.0, g = (float)color.g / 255.0,
        b = (float)color.b / 255.0;
  convert(r, g, b);
  color = TPixel32((int)(r * 255.0 + 0.5), (int)(g * 255.0 + 0.5),
                   (int)(b * 255.0 + 0.5), color.m);
}

//-----------------------------------------------------------------------------

void Lut3d::convert(const TRaster32P &picture) const {
  if (isEmpty()) return;
  TPixel32 from, to;  // neighbours are often the same
  convert(to);
  for (int y = 0; y < picture->getLy(); ++y) {
    TPixel32 *pix = picture->pixels(y), *end = pix + picture->getLx();
    for (; pix != end; ++pix) {
      if (*pix != from) convert(to = from = *pix);
      *pix = to;
    }
  }
}
