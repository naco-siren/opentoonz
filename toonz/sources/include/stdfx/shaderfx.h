#pragma once

#ifndef SHADERFX_H
#define SHADERFX_H

#include "stdfx/shaderprograms.h"

#undef DVAPI
#undef DVVAR
#ifdef TNZSTDFXGL_EXPORTS  // tnzstdfxgl, since step 19e
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//=========================================================

// OpenGL for the fxs that have a use for it (tnzstdfxgl, out of stdfx since
// step 19e of doc/nexttoonz_core_noqt.md; the fxs themselves are stdfx's
// again since step 9 of doc/nexttoonz_phase3_canvas.md): the desktop programs
// that render or read scenes link the library and call initStdFxGl() in
// main(), before loadShaderInterfaces() (stdfx/shaderprograms.h), which
// those that render shader fxs then call.

//! Has OpenGL run the shader fxs' programs, and draw the flow paint brush
//! where the canvas does not.
DVAPI void initStdFxGl();

//! loadShaderInterfaces() for a program that renders through the engine
//! (nt::EngineConfig::installFxs): makes sure first of what rendering these
//! fxs needs, the "mainScope" object their OpenGL context hangs from, which
//! it makes if the program has not, and throws a TException when there is no
//! QGuiApplication.
void DVAPI installShaderFxs(const TFilePath &shaderInterfacesFolder);

#endif  // SHADERFX_H
