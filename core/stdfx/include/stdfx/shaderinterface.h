#pragma once

#ifndef SHADERINTERFACE_H
#define SHADERINTERFACE_H

// TnzBase includes
#include "tparamuiconcept.h"

// TnzCore includes
#include "tpersist.h"
#include "tfilepath.h"

// STD includes
#include <string>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TNZSTDFX_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//=========================================================

//**********************************************************************
//    ShaderInterface  declaration
//**********************************************************************

/*!
  A ShaderInterface represents interface data to a GLSL shader program.

\par Rationale

  OpenGL shaders are supplied as text to be compiled at run-time by a
  GLSL compiler. In our case, the specified text is assumed to be stored in
  one or more files on hard-disk.
\n\n
  However, in order for an executable to correctly interface a GLSL
  shader program, further interface data must be supplied in some form.

  Interface data include the path of the GLSL shader program file and
  parameters to be bound by the executable before the shader is run.

\par Usage

  A ShaderInterface is loaded from an xml file. Since an interface could
  be loaded incorrectly, remember to check the isValid() method to ensure
  that the loading process succeeds.

  A loaded ShaderInterface allows access to shader parameters and to the
  paths of the program files. Running them is ShaderPrograms' (since step 9
  of doc/nexttoonz_phase3_canvas.md; the class was tnzstdfxgl's, with Qt's
  and OpenGL's types).
*/
class DVAPI ShaderInterface final : public TPersist {
public:  // Enums
  enum ParameterConceptType {
    CONCEPT_NONE,
    PERCENT,
    LENGTH,
    ANGLE,
    POINT,
    RADIUS_UI,
    WIDTH_UI,
    ANGLE_UI,
    POINT_UI,
    XY_UI,
    VECTOR_UI,
    POLAR_UI,
    SIZE_UI,
    QUAD_UI,
    RECT_UI,
    COMPASS_UI,
    COMPASS_SPIN_UI,

    CONCEPTSCOUNT,
    UI_CONCEPTS = RADIUS_UI
  };

  enum ParameterType {
    PARAMETER_UNKNOWN,
    BOOL,
    FLOAT,
    VEC2,
    VEC3,
    VEC4,
    INT,
    IVEC2,
    IVEC3,
    IVEC4,
    RGBA,
    RGB,
    TYPESCOUNT
  };

  enum HandledWorldTransformsType { HWT_UNKNOWN, ANY, ISOTROPIC, HWTCOUNT };

public:  // Sub-classes
  class ParameterConcept final : public TPersist {
    PERSIST_DECLARATION(ParameterConcept)

  public:
    ParameterConceptType m_type;  //!< The concept type (typically composite)
    std::string m_label;          //!< Name to be shown for ui concepts
    std::vector<std::string>
        m_parameterNames;  //!< The involved parameters (by name)

  public:
    ParameterConcept() : m_type(CONCEPT_NONE) {}
    ParameterConcept(ParameterConceptType type, const std::string &label)
        : m_type(type), m_label(label) {}

    bool isUI() const {
      return m_type >= UI_CONCEPTS && m_type < CONCEPTSCOUNT;
    }

  protected:
    void saveData(TOStream &os) override;
    void loadData(TIStream &is) override;
  };

  union ParameterValue {
    bool m_bool;
    float m_float;
    float m_vec2[2];
    float m_vec3[3];
    float m_vec4[4];
    int m_int;
    int m_ivec2[2];
    int m_ivec3[3];
    int m_ivec4[4];
    unsigned char m_rgba[4];
    unsigned char m_rgb[3];
  };

  class Parameter final : public TPersist {
    PERSIST_DECLARATION(Parameter)

  public:
    ParameterType m_type;
    std::string m_name;

    ParameterValue m_default;
    ParameterValue m_range[2];

    ParameterConcept m_concept;

  public:
    Parameter() : m_type(PARAMETER_UNKNOWN) {}
    Parameter(ParameterType type, const std::string &name)
        : m_type(type), m_name(name) {}

  protected:
    void saveData(TOStream &os) override;
    void loadData(TIStream &is) override;
  };

  class ShaderData final : public TPersist {
    PERSIST_DECLARATION(ShaderData)

  public:
    std::string m_name;     //!< A name associated to the shader action
    TFilePath m_path;       //!< The shader program's file path
    bool m_vertex = false;  //!< A vertex shader, or else a fragment shader

  public:
    bool isValid() const { return !m_path.isEmpty(); }

  protected:
    void saveData(TOStream &os) override;
    void loadData(TIStream &is) override;
  };

public:  // Public methods
  ShaderInterface();

  bool isValid() const;

  const std::vector<Parameter> &parameters() const;
  const std::vector<std::string> &inputPorts() const;

  const ShaderData &mainShader() const;
  const ShaderData &inputPortsShader() const;
  const ShaderData &bboxShader() const;

  HandledWorldTransformsType hwtType() const;

  const std::vector<ParameterConcept> &parameterConcepts() const {
    return m_parConcepts;
  }

protected:
  void clear();

  void saveData(TOStream &os) override;
  void loadData(TIStream &is) override;

private:
  PERSIST_DECLARATION(ShaderInterface)

  ShaderData m_mainShader;              //!< Main (fragment) shader data
  std::vector<Parameter> m_parameters;  //!< List of parameters for the shader
  std::vector<ParameterConcept>
      m_parConcepts;  //!< List of (composite) parameter concepts

  std::vector<std::string> m_ports;
  ShaderData m_portsShader;  //!< (Vertex) shader dedicated to input
                             //!< ports' geometries calculation
  ShaderData m_bboxShader;   //!< (Vertex) shader dedicated to extracting
                             //!< the fx's bbox
  HandledWorldTransformsType m_hwt;  //!< World transform types \a handled by
                                     //!< associated ShaderFx instances
};

#endif  // SHADERINTERFACE_H
