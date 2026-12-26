#pragma once

#ifndef SHADERPROGRAMS_H
#define SHADERPROGRAMS_H

// The shader fxs ("SHADER_" and a name), step 9 of
// doc/nexttoonz_phase3_canvas.md. Each is declared from an interface file of
// library/shaders (ShaderInterface); the fx itself, its parameters, ports and
// tiles, is stdfx's (shaderfx.cpp). What runs its programs is behind
// ShaderPrograms:
//
//   - OpenGL, the GLSL files themselves: the desktop's (tnzstdfxgl installs
//     it, initStdFxGl()). Runs any interface.
//   - the CPU, always there: the programs of the fxs that come with
//     NextToonz, written again in C++. It draws them where there is no
//     OpenGL (the build without Qt, the iPad); the GLSL files are not read.
//
// An interface that nothing here can run is not declared: a scene that uses
// it opens with a placeholder (fxplaceholder.h).

#include "stdfx/shaderinterface.h"

#include "tgeometry.h"
#include "traster.h"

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

//=============================================================================

//! The value of a parameter at a frame, as the programs' uniform variable.
struct ShaderValue {
  std::string name;
  ShaderInterface::ParameterType type = ShaderInterface::PARAMETER_UNKNOWN;
  float v[4] = {0, 0, 0, 0};  //!< FLOAT, VEC2; RGBA and RGB in 0 to 1
  int i      = 0;             //!< INT and BOOL
};
typedef std::vector<ShaderValue> ShaderValues;

//! An input port's picture. Without a raster (nothing connected, or nothing
//! in its rect) the programs read opaque black, as from an OpenGL texture
//! that is not there.
struct ShaderInput {
  TRasterP raster;
  TAffine outputToInput;  //!< from the output's pixels to 0..1 in the raster
  TAffine inputToOutput;
};

//=============================================================================

class DVAPI ShaderPrograms {
public:
  virtual ~ShaderPrograms();

  //! Whether it runs this fx's programs, here and now.
  virtual bool handles(const ShaderInterface &si) = 0;

  //! The fx's bounding box from its inputs', TConsts::infiniteRectD among
  //! them. False: it cannot tell.
  virtual bool bbox(const ShaderInterface &si, const ShaderValues &values,
                    const std::vector<TRectD> &inputs, TRectD &bbox) = 0;

  //! What the fx reads of each input to draw \p output (in the reference
  //! \p worldToOutput leads to). False: it cannot tell.
  virtual bool inputs(const ShaderInterface &si, const ShaderValues &values,
                      const TRectD &output, const TAffine &worldToOutput,
                      std::vector<TRectD> &rects,
                      std::vector<TAffine> &worldToInput) = 0;

  //! Draws the whole of \p out, a TRaster32P or a TRaster64P;
  //! \p worldToOutput leads to its pixels.
  virtual void draw(const ShaderInterface &si, const ShaderValues &values,
                    const TAffine &worldToOutput,
                    const std::vector<ShaderInput> &inputs, int bpp,
                    const TRasterP &out) = 0;

  //! The CPU's.
  static ShaderPrograms &cpu();
  //! Preferred to the CPU's from now on, where it handles an fx; not owned.
  static void install(ShaderPrograms *programs);
  //! The ones that run this fx; null when none does.
  static ShaderPrograms *of(const ShaderInterface &si);
};

//! Declares the shader fxs of a folder (library/shaders) that can be run.
//! To be called after the programs are installed.
void DVAPI loadShaderInterfaces(const TFilePath &shaderInterfacesFolder);

#endif  // SHADERPROGRAMS_H
