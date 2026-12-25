

// TnzBase includes
#include "trasterfx.h"

#include "ttzpimagefx.h"

#include "tconvert.h"

//**********************************************************************************************
//    Global  functions
//**********************************************************************************************

void parseIndexes(std::string indexes, std::vector<std::string> &items) {
#ifdef _MSC_VER
  char seps[] = " ,;";
  char *token;
  if (indexes == "all" || indexes == "All" || indexes == "ALL")
    indexes = "0-4095";
  char *context = 0;
  token         = strtok_s((char *)(indexes.c_str()), seps, &context);
  while (token != NULL) {
    items.push_back(token);
    token = strtok_s(NULL, seps, &context);
  }
#else
  char seps[] = " ,;";
  char *token;
  if (indexes == "all" || indexes == "All" || indexes == "ALL")
    indexes = "0-4095";
  token = strtok((char *)(indexes.c_str()), seps);
  while (token != NULL) {
    items.push_back(token);
    token = strtok(NULL, seps);
  }
#endif
}

//-------------------------------------------------------------------

void insertIndexes(std::vector<std::string> items,
                   PaletteFilterFxRenderData *t) {
  for (int i = 0; i < (int)items.size(); i++) {
    char *starttoken, *endtoken;
    char subseps[]  = "-";
    std::string tmp = items[i];
#ifdef _MSC_VER
    char *context = 0;
    starttoken    = strtok_s((char *)tmp.c_str(), subseps, &context);
    endtoken      = strtok_s(NULL, subseps, &context);
#else
    starttoken = strtok((char *)tmp.c_str(), subseps);
    endtoken   = strtok(NULL, subseps);
#endif
    if (!starttoken || !isInt(starttoken)) continue;
    if (!endtoken) {
      int index;
      index = std::stoi(starttoken);
      t->m_colors.insert(index);
    } else if (isInt(endtoken)) {
      int start, end;
      start = std::stoi(starttoken);
      end   = std::stoi(endtoken);
      for (int i = start; i <= end; i++) t->m_colors.insert(i);
    }
  }
}

//**********************************************************************************************
//    ExternalPaletteFxRenderData  implementation
//**********************************************************************************************

ExternalPaletteFxRenderData::ExternalPaletteFxRenderData(
    TPaletteP palette, const std::string &name)
    : m_palette(palette), m_name(name) {}

//------------------------------------------------------------------------------

bool ExternalPaletteFxRenderData::operator==(
    const TRasterFxRenderData &data) const {
  return false;  // non sono capace. non ho i pezzi per browsare nell'albero da
                 // qui.
}

//------------------------------------------------------------------------------

std::string ExternalPaletteFxRenderData::toString() const { return m_name; }

//**********************************************************************************************
//    PaletteFilterFxRenderData  implementation
//**********************************************************************************************

PaletteFilterFxRenderData::PaletteFilterFxRenderData() {
  m_keep = false;
  m_type = eApplyToInksAndPaints;
}

//------------------------------------------------------------------------------

bool PaletteFilterFxRenderData::operator==(
    const TRasterFxRenderData &data) const {
  const PaletteFilterFxRenderData *theData =
      dynamic_cast<const PaletteFilterFxRenderData *>(&data);
  if (!theData) return false;

  return (theData->m_colors == m_colors && theData->m_type == m_type &&
          theData->m_keep == m_keep);
}

//------------------------------------------------------------------------------

std::string PaletteFilterFxRenderData::toString() const {
  std::string alias;
  std::set<int>::const_iterator it = m_colors.begin();
  // a comma after each: 1 and 12 are not 112 (known issue 151)
  for (; it != m_colors.end(); ++it) alias += std::to_string(*it) + ",";
  alias += "keep=" + std::to_string(m_keep);
  alias += "type=" + std::to_string(m_type);
  return alias;
}

//**********************************************************************************************
//    SandorFxRenderData  implementation
//**********************************************************************************************

SandorFxRenderData::SandorFxRenderData(Type type, int argc,
                                       const std::string argv[], int border,
                                       int shrink, const TRectD &controllerBBox,
                                       const TRasterP &controller)
    : m_type(type)
    , m_border(border)
    , m_shrink(shrink)
    , m_blendParams()
    , m_callParams()
    , m_contourParams()
    , m_argc(argc)
    , m_controllerBBox(controllerBBox)
    , m_controller(controller)
    , m_controllerAlias() {
  for (int i = 0; i < 12; i++) {
    if (i < argc) m_args[i] = argv[i];
    m_argv[i] = i < argc ? m_args[i].c_str() : nullptr;
  }
}

//------------------------------------------------------------------------------

// What the picture is drawn with: the parameters as text (m_args), and the
// structs of parameters, which the fxs fill too and of which the blend reads
// the smoothness and the bounding boxes the sizes. The alias had the structs
// only, without the type and with m_upWDiagonal in place of m_doWDiagonal
// (known issue 151); it has all of them now, exactly.
namespace {
std::string paramsString(const SandorFxRenderData &d) {
  auto x = [](double v) { return ::to_exact_string(v) + " "; };
  auto b = [](bool v) { return std::string(v ? "1 " : "0 "); };
  std::string s;
  switch (d.m_type) {
  case BlendTz: {
    const BlendTzParams &p = d.m_blendParams;
    s = ::to_string(p.m_colorIndex) + " " + b(p.m_noBlending) + x(p.m_amount) +
        x(p.m_smoothness) + std::to_string(p.m_superSampling);
    break;
  }
  case Calligraphic:
  case OutBorder: {
    const CalligraphicParams &p = d.m_callParams;
    s = ::to_string(p.m_colorIndex) + " " + x(p.m_thickness) +
        x(p.m_horizontal) + x(p.m_vertical) + x(p.m_upWDiagonal) +
        x(p.m_doWDiagonal) + x(p.m_accuracy) + x(p.m_noise);
    break;
  }
  case ArtAtContour: {
    const ArtAtContourParams &p = d.m_contourParams;
    s = ::to_string(p.m_colorIndex) + " " + x(p.m_maxSize) + x(p.m_minSize) +
        x(p.m_maxOrientation) + x(p.m_minOrientation) + b(p.m_randomness) +
        x(p.m_maxDistance) + x(p.m_minDistance) + x(p.m_density) +
        b(p.m_keepLine) + b(p.m_keepColor) + b(p.m_includeAlpha) +
        x(d.m_controllerBBox.x0) + x(d.m_controllerBBox.y0) +
        x(d.m_controllerBBox.x1) + x(d.m_controllerBBox.y1);
    break;
  }
  }
  return s;
}
}  // namespace

bool SandorFxRenderData::operator==(const TRasterFxRenderData &data) const {
  const SandorFxRenderData *theData =
      dynamic_cast<const SandorFxRenderData *>(&data);
  if (!theData) return false;

  if (theData->m_type != m_type || theData->m_argc != m_argc ||
      theData->m_border != m_border || theData->m_shrink != m_shrink ||
      theData->m_controllerAlias != m_controllerAlias)
    return false;
  for (int i = 0; i < m_argc; i++)
    if (theData->m_args[i] != m_args[i]) return false;
  return paramsString(*theData) == paramsString(*this);
}

//------------------------------------------------------------------------------

std::string SandorFxRenderData::toString() const {
  std::string alias = "sandor" + std::to_string(m_type) + "(";
  for (int i = 0; i < m_argc; i++) alias += m_args[i] + ";";
  alias += std::to_string(m_border) + ";" + std::to_string(m_shrink) + ";" +
           m_controllerAlias + ";" + paramsString(*this) + ")";
  return alias;
}

//------------------------------------------------------------------------------

bool SandorFxRenderData::getEnlargement(double scale,
                                        double &enlargement) const {
  switch (m_type) {
  case BlendTz: {
    // Nothing happen, unless we have color 0 among the blended ones. In such
    // case, we have to enlarge the bbox proportionally to the amount param.
    std::vector<std::string> items;
    std::string indexes = std::string(m_argv[0]);
    parseIndexes(indexes, items);
    PaletteFilterFxRenderData paletteFilterData;
    insertIndexes(items, &paletteFilterData);

    if (paletteFilterData.m_colors.empty() ||
        *paletteFilterData.m_colors.begin() != 0)
      return false;
    enlargement = m_blendParams.m_amount * scale;
    return true;
  }

  case Calligraphic:
  case OutBorder:
    enlargement = m_callParams.m_thickness * scale;
    return true;

  case ArtAtContour:
    enlargement = std::max(tceil(m_controllerBBox.getLx()),
                           tceil(m_controllerBBox.getLy())) *
                  m_contourParams.m_maxSize * scale;
    return true;

  default:
    assert(false);
    return false;
  }
}

//------------------------------------------------------------------------------

TRectD SandorFxRenderData::getBBoxEnlargement(const TRectD &bbox) {
  double enlargement;
  return getEnlargement(1.0, enlargement) ? bbox.enlarge(enlargement) : bbox;
}

//------------------------------------------------------------------------------

int getSandorEnlargement(const std::vector<TRasterFxRenderDataP> &fxs,
                         double scale) {
  // The most of them: each fx draws on the same raster. It was the last one's
  // (known issue 152). One alone gives what it gave, with none it is 1.
  bool any        = false;
  int enlargement = 1;
  for (const TRasterFxRenderDataP &fx : fxs) {
    auto *sandorData = dynamic_cast<SandorFxRenderData *>(fx.getPointer());
    double value;
    if (sandorData && sandorData->getEnlargement(scale, value)) {
      enlargement = any ? std::max(enlargement, (int)value) : (int)value;
      any         = true;
    }
  }
  return enlargement;
}
