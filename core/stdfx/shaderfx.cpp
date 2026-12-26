// The shader fxs: see stdfx/shaderprograms.h.

#include "stdfx/shaderprograms.h"

#include "stdfx.h"

#include "tfilepath_io.h"
#include "tfxparam.h"
#include "tparamset.h"
#include "tparamuiconcept.h"
#include "tstream.h"
#include "tsystem.h"

#include <algorithm>
#include <map>
#include <memory>

//****************************************************************************
//    Local Namespace  stuff
//****************************************************************************

namespace {

class ShaderFxDeclaration;

// By name
std::map<std::string, ShaderFxDeclaration *> &declarations() {
  static std::map<std::string, ShaderFxDeclaration *> theDeclarations;
  return theDeclarations;
}

enum Measures { NONE, PERCENT, LENGTH, ANGLE, MEASURESCOUNT };

static const std::string l_measureNames[MEASURESCOUNT] = {"", "percentage",
                                                          "fxLength", "angle"};

static const TParamUIConcept::Type
    l_conceptTypes[ShaderInterface::CONCEPTSCOUNT -
                   ShaderInterface::UI_CONCEPTS] = {
        TParamUIConcept::RADIUS,  TParamUIConcept::WIDTH,
        TParamUIConcept::ANGLE,   TParamUIConcept::POINT,
        TParamUIConcept::POINT_2, TParamUIConcept::VECTOR,
        TParamUIConcept::POLAR,   TParamUIConcept::SIZE,
        TParamUIConcept::QUAD,    TParamUIConcept::RECT,
        TParamUIConcept::COMPASS, TParamUIConcept::COMPASS_SPIN};

inline void ceilRect(TRectD &rect) {
  rect.x0 = tfloor(rect.x0), rect.y0 = tfloor(rect.y0);
  rect.x1 = tceil(rect.x1), rect.y1 = tceil(rect.y1);
}

//****************************************************************************
//    Shader Fx  declaration
//****************************************************************************

class ShaderFx final : public TStandardZeraryFx {
  FX_PLUGIN_DECLARATION(ShaderFx)

  const ShaderInterface *m_shaderInterface;  //!< Shader fx 'description'.
  // One for each of the interface's parameters, the member of its type (none
  // for vec3, vec4, ivec2...). They stay where they are: the fx's parameters
  // are bound to them.
  struct Param {
    TBoolParamP m_bool;
    TDoubleParamP m_float;
    TPointParamP m_vec2;
    TIntParamP m_int;
    TPixelParamP m_color;
  };
  std::vector<Param> m_params;
  std::vector<TParamUIConcept>
      m_uiConcepts;  //!< UI concepts related to m_params.
  std::vector<std::unique_ptr<TRasterFxPort>>
      m_inputPorts;  //!< Input ports for the shader fx.

public:
  ShaderFx(const ShaderInterface *shaderInterface)
      : m_shaderInterface(shaderInterface) {
    initialize();
  }

  void initialize();

  void getParamUIs(TParamUIConcept *&params, int &length) override;
  bool doGetBBox(double frame, TRectD &bBox,
                 const TRenderSettings &info) override;
  bool canHandle(const TRenderSettings &info, double frame) override;

  void doDryCompute(TRectD &rect, double frame,
                    const TRenderSettings &ri) override;
  void doCompute(TTile &tile, double frame, const TRenderSettings &ri) override;

private:
  ShaderValues values(double frame) const;

  void getInputData(ShaderPrograms &programs, const TRectD &rect, double frame,
                    const TRenderSettings &ri, std::vector<TRectD> &inputRects,
                    std::vector<TAffine> &inputAffines);
};

//****************************************************************************
//    ShaderFxDeclaration  definition
//****************************************************************************

class ShaderFxDeclaration final : public TFxDeclaration {
  ShaderInterface m_shaderInterface;

public:
  ShaderFxDeclaration(const ShaderInterface &shaderInterface)
      : TFxDeclaration(TFxInfo(shaderInterface.mainShader().m_name, false))
      , m_shaderInterface(shaderInterface) {}

  TPersist *create() const override { return new ShaderFx(&m_shaderInterface); }
};

//****************************************************************************
//    Shader Fx  implementation
//****************************************************************************

void ShaderFx::initialize() {
  struct {
    ShaderFx *m_this;

    inline void addUiConcept(const ShaderInterface::Parameter &siParam,
                             const TParamP &param) {
      if (siParam.m_concept.m_type >= ShaderInterface::UI_CONCEPTS &&
          siParam.m_concept.m_type < ShaderInterface::CONCEPTSCOUNT) {
        m_this->m_uiConcepts.push_back(TParamUIConcept());

        TParamUIConcept &uiConcept = m_this->m_uiConcepts.back();
        uiConcept.m_type  = ::l_conceptTypes[siParam.m_concept.m_type -
                                             ShaderInterface::UI_CONCEPTS];
        uiConcept.m_label = siParam.m_concept.m_label;
        uiConcept.m_params.push_back(param);
      }
    }

    inline void addUiConcept(
        const ShaderInterface::ParameterConcept &paramConcept) {
      if (!paramConcept.isUI() || paramConcept.m_parameterNames.empty()) return;

      TParamUIConcept uiConcept = {
          ::l_conceptTypes[paramConcept.m_type - ShaderInterface::UI_CONCEPTS],
          paramConcept.m_label};

      int n, nCount = int(paramConcept.m_parameterNames.size());
      for (n = 0; n != nCount; ++n) {
        TParam *param =
            m_this->getParams()->getParam(paramConcept.m_parameterNames[n]);
        if (!param) break;

        uiConcept.m_params.push_back(param);
      }

      if (uiConcept.m_params.size() == paramConcept.m_parameterNames.size())
        m_this->m_uiConcepts.push_back(uiConcept);
    }

  } locals = {this};

  assert(m_params.empty());  // Interfaces should not be re-set

  // Allocate parameters following the specified interface
  const std::vector<ShaderInterface::Parameter> &siParams =
      m_shaderInterface->parameters();

  int p, pCount = int(siParams.size());
  m_params.resize(pCount);

  for (p = 0; p != pCount; ++p) {
    const ShaderInterface::Parameter &siParam = siParams[p];

    switch (siParam.m_type) {
    case ShaderInterface::BOOL: {
      TBoolParamP param(siParam.m_default.m_bool);

      m_params[p].m_bool = param;
      bindParam(this, siParam.m_name, m_params[p].m_bool);

      break;
    }

    case ShaderInterface::FLOAT: {
      TDoubleParamP param(siParam.m_default.m_float);
      param->setValueRange(siParam.m_range[0].m_float,
                           siParam.m_range[1].m_float);

      locals.addUiConcept(siParam, param);

      switch (siParam.m_concept.m_type) {
      case ShaderInterface::PERCENT:
        param->setMeasureName(l_measureNames[PERCENT]);
        break;

      case ShaderInterface::LENGTH:
      case ShaderInterface::RADIUS_UI:
      case ShaderInterface::WIDTH_UI:
      case ShaderInterface::SIZE_UI:
        param->setMeasureName(l_measureNames[LENGTH]);
        break;

      case ShaderInterface::ANGLE:
      case ShaderInterface::ANGLE_UI:
        param->setMeasureName(l_measureNames[ANGLE]);
        break;
      default:
        break;
      }

      m_params[p].m_float = param;
      bindParam(this, siParam.m_name, m_params[p].m_float);
      break;
    }

    case ShaderInterface::VEC2: {
      TPointParamP param(
          TPointD(siParam.m_default.m_vec2[0], siParam.m_default.m_vec2[1]));

      param->getX()->setValueRange(siParam.m_range[0].m_vec2[0],
                                   siParam.m_range[1].m_vec2[0]);
      param->getY()->setValueRange(siParam.m_range[0].m_vec2[1],
                                   siParam.m_range[1].m_vec2[1]);

      locals.addUiConcept(siParam, param);

      switch (siParam.m_concept.m_type) {
      case ShaderInterface::PERCENT:
        param->getX()->setMeasureName(l_measureNames[PERCENT]);
        param->getY()->setMeasureName(l_measureNames[PERCENT]);
        break;

      case ShaderInterface::LENGTH:
      case ShaderInterface::POINT:
      case ShaderInterface::POINT_UI:
      case ShaderInterface::VECTOR_UI:
      case ShaderInterface::WIDTH_UI:
      case ShaderInterface::SIZE_UI:
        param->getX()->setMeasureName(l_measureNames[LENGTH]);
        param->getY()->setMeasureName(l_measureNames[LENGTH]);
        break;

      case ShaderInterface::ANGLE:
      case ShaderInterface::ANGLE_UI:
        param->getX()->setMeasureName(l_measureNames[ANGLE]);
        param->getY()->setMeasureName(l_measureNames[ANGLE]);
        break;
      default:
        break;
      }

      m_params[p].m_vec2 = param;
      bindParam(this, siParam.m_name, m_params[p].m_vec2);
      break;
    }

    case ShaderInterface::INT: {
      TIntParamP param(siParam.m_default.m_int);
      param->setValueRange(siParam.m_range[0].m_int, siParam.m_range[1].m_int);

      m_params[p].m_int = param;
      bindParam(this, siParam.m_name, m_params[p].m_int);
      break;
    }

    case ShaderInterface::RGBA: {
      TPixelParamP param(
          TPixel32(siParam.m_default.m_rgba[0], siParam.m_default.m_rgba[1],
                   siParam.m_default.m_rgba[2], siParam.m_default.m_rgba[3]));

      m_params[p].m_color = param;
      bindParam(this, siParam.m_name, m_params[p].m_color);
      break;
    }

    case ShaderInterface::RGB: {
      TPixelParamP param(TPixel32(siParam.m_default.m_rgb[0],
                                  siParam.m_default.m_rgb[1],
                                  siParam.m_default.m_rgb[2]));

      param->enableMatte(false);

      m_params[p].m_color = param;
      bindParam(this, siParam.m_name, m_params[p].m_color);
      break;
    }
    default:
      break;
    }
  }

  // Add composite UI concepts
  const std::vector<ShaderInterface::ParameterConcept> &parConcepts =
      m_shaderInterface->parameterConcepts();

  int c, cCount = int(parConcepts.size());
  for (c = 0; c != cCount; ++c) locals.addUiConcept(parConcepts[c]);

  // Add input ports
  const std::vector<std::string> &inputPorts = m_shaderInterface->inputPorts();

  int i, iCount = int(inputPorts.size());
  m_inputPorts.reserve(iCount);

  for (i = 0; i != iCount; ++i) {
    m_inputPorts.emplace_back(new TRasterFxPort);
    addInputPort(inputPorts[i], *m_inputPorts[i]);
  }
}

//-------------------------------------------------------------------

void ShaderFx::getParamUIs(TParamUIConcept *&params, int &length) {
  length = int(m_uiConcepts.size());
  params = new TParamUIConcept[length];

  std::copy(m_uiConcepts.begin(), m_uiConcepts.end(), params);
}

//-------------------------------------------------------------------

ShaderValues ShaderFx::values(double frame) const {
  const std::vector<ShaderInterface::Parameter> &siParams =
      m_shaderInterface->parameters();
  assert(siParams.size() == m_params.size());

  ShaderValues values(siParams.size());
  for (size_t p = 0; p < siParams.size(); ++p) {
    ShaderValue &value = values[p];
    value.name         = siParams[p].m_name;
    value.type         = siParams[p].m_type;

    switch (value.type) {
    case ShaderInterface::BOOL:
      value.i = m_params[p].m_bool->getValue();
      break;
    case ShaderInterface::FLOAT:
      value.v[0] = (float)m_params[p].m_float->getValue(frame);
      break;
    case ShaderInterface::VEC2: {
      const TPointD point = m_params[p].m_vec2->getValue(frame);
      value.v[0]          = (float)point.x;
      value.v[1]          = (float)point.y;
      break;
    }
    case ShaderInterface::INT:
      value.i = m_params[p].m_int->getValue();
      break;
    case ShaderInterface::RGBA:
    case ShaderInterface::RGB: {
      const TPixel32 color = m_params[p].m_color->getValue(frame);
      value.v[0]           = (float)color.r / 255.0f;
      value.v[1]           = (float)color.g / 255.0f;
      value.v[2]           = (float)color.b / 255.0f;
      value.v[3]           = (float)color.m / 255.0f;
      break;
    }
    default:
      break;
    }
  }
  return values;
}

//-------------------------------------------------------------------

bool ShaderFx::doGetBBox(double frame, TRectD &bbox,
                         const TRenderSettings &info) {
  // Remember: info.m_affine MUST NOT BE CONSIDERED in doGetBBox's
  // implementation
  bbox = TConsts::infiniteRectD;
  if (!m_shaderInterface->bboxShader().isValid()) return true;

  ShaderPrograms *programs = ShaderPrograms::of(*m_shaderInterface);
  if (!programs) return true;

  std::vector<TRectD> inputs(m_inputPorts.size());
  for (size_t p = 0; p < inputs.size(); ++p) {
    TRasterFxPort &port = *m_inputPorts[p];
    TRectD inputBBox;
    if (port.isConnected() && port->doGetBBox(frame, inputBBox, info))
      inputs[p] = inputBBox;
  }

  // OpenGL cannot tell on macOS (known issue 15); the CPU does for the fxs it
  // draws
  if (!programs->bbox(*m_shaderInterface, values(frame), inputs, bbox) &&
      !ShaderPrograms::cpu().bbox(*m_shaderInterface, values(frame), inputs,
                                  bbox))
    bbox = TConsts::infiniteRectD;
  return true;
}

//-------------------------------------------------------------------

bool ShaderFx::canHandle(const TRenderSettings &info, double frame) {
  return (m_shaderInterface->hwtType() == ShaderInterface::ANY)
             ? true
             : isAlmostIsotropic(info.m_affine);
}

//-------------------------------------------------------------------

void ShaderFx::getInputData(ShaderPrograms &programs, const TRectD &rect,
                            double frame, const TRenderSettings &ri,
                            std::vector<TRectD> &inputRects,
                            std::vector<TAffine> &inputAffines) {
  inputRects.resize(m_inputPorts.size());
  inputAffines.resize(m_inputPorts.size());

  if (m_shaderInterface->inputPortsShader().isValid())
    for (ShaderPrograms *teller : {&programs, &ShaderPrograms::cpu()})
      if (teller->inputs(*m_shaderInterface, values(frame), rect, ri.m_affine,
                         inputRects, inputAffines))
        return;

  // Without the program, or one that can run it, the inputs are asked for the
  // output's rect
  std::fill(inputRects.begin(), inputRects.end(), rect);
  std::fill(inputAffines.begin(), inputAffines.end(), ri.m_affine);
}

//-------------------------------------------------------------------

void ShaderFx::doCompute(TTile &tile, double frame,
                         const TRenderSettings &info) {
  ShaderPrograms *programs = ShaderPrograms::of(*m_shaderInterface);
  if (!programs) return;

  const TDimension dim = tile.getRaster()->getSize();
  const TRectD tileRect(tile.m_pos, TDimensionD(dim.lx, dim.ly));
  const TAffine worldToPixels = TTranslation(-tile.m_pos) * info.m_affine;

  std::vector<ShaderInput> inputs(m_inputPorts.size());
  // the tiles stay until it is drawn: they hold the rasters in the cache
  std::unique_ptr<TTile[]> inTiles(new TTile[inputs.size()]);
  if (!inputs.empty()) {
    std::vector<TRectD> rects;
    std::vector<TAffine> affines;
    getInputData(*programs, tileRect, frame, info, rects, affines);

    for (size_t p = 0; p < inputs.size(); ++p) {
      TRasterFxPort &port = *m_inputPorts[p];
      TRectD &rect        = rects[p];
      if (port.isConnected() && rect.getLx() > 0.0 && rect.getLy() > 0.0) {
        ceilRect(rect);

        TRenderSettings inputInfo(info);
        inputInfo.m_affine = affines[p];

        port->allocateAndCompute(
            inTiles[p], rect.getP00(),
            TDimension(tround(rect.getLx()), tround(rect.getLy())),
            tile.getRaster(), frame, inputInfo);
        inputs[p].raster = inTiles[p].getRaster();
      }

      inputs[p].inputToOutput =
          TAffine(worldToPixels *                // World to Output
                  affines[p].inv() *             // Input to World
                  TTranslation(rect.getP00()) *  // Texture to Input
                  TScale(rect.getLx(), rect.getLy()));
      inputs[p].outputToInput = inputs[p].inputToOutput.inv();
    }
  }

  programs->draw(*m_shaderInterface, values(frame), worldToPixels, inputs,
                 info.m_bpp, tile.getRaster());
}

//-------------------------------------------------------------------

void ShaderFx::doDryCompute(TRectD &rect, double frame,
                            const TRenderSettings &info) {
  if (m_inputPorts.empty()) return;
  ShaderPrograms *programs = ShaderPrograms::of(*m_shaderInterface);
  if (!programs) return;

  std::vector<TRectD> rects;
  std::vector<TAffine> affines;
  getInputData(*programs, rect, frame, info, rects, affines);

  for (size_t p = 0; p < rects.size(); ++p) {
    TRasterFxPort &port = *m_inputPorts[p];
    TRectD &inRect      = rects[p];
    if (!port.isConnected() || inRect.getLx() <= 0.0 || inRect.getLy() <= 0.0)
      continue;
    ceilRect(inRect);

    TRenderSettings inputInfo(info);
    inputInfo.m_affine = affines[p];
    port->dryCompute(inRect, frame, inputInfo);
  }
}

//------------------------------------------------------------------

const TPersistDeclaration *ShaderFx::getDeclaration() const {
  auto it = declarations().find(m_shaderInterface->mainShader().m_name);
  return it == declarations().end() ? nullptr : it->second;
}

ShaderPrograms *installedPrograms = nullptr;

}  // namespace

//****************************************************************************
//    ShaderPrograms
//****************************************************************************

ShaderPrograms::~ShaderPrograms() {}

void ShaderPrograms::install(ShaderPrograms *programs) {
  installedPrograms = programs;
}

ShaderPrograms *ShaderPrograms::of(const ShaderInterface &si) {
  if (installedPrograms && installedPrograms->handles(si))
    return installedPrograms;
  return cpu().handles(si) ? &cpu() : nullptr;
}

//****************************************************************************
//    Shader Interfaces  loading function
//****************************************************************************

void loadShaderInterfaces(const TFilePath &shadersFolder) {
  // Scan the shaders folder for xml (shader interface) files
  TFilePathSet files;
  try {
    files = TSystem::readDirectory(shadersFolder, false);
  } catch (const TException &) {
    return;  // no such folder
  }
  files.sort();

  for (const TFilePath &file : files) {
    if (file.getType() != "xml") continue;
    TIStream is(file);

    // Try to load a ShaderInterface instance for the file
    ShaderInterface shaderInterface;
    is >> shaderInterface;
    if (!shaderInterface.isValid()) continue;

    // Store a ShaderFx factory for the interface. Installed programs run any
    // interface, whether or not they can on this machine (they say so when
    // one is drawn).
    const std::string &name = shaderInterface.mainShader().m_name;
    if (declarations().count(name)) continue;
    if (!installedPrograms && !ShaderPrograms::cpu().handles(shaderInterface))
      continue;
    declarations()[name] = new ShaderFxDeclaration(shaderInterface);
  }
}
