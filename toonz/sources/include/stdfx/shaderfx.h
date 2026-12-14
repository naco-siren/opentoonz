#pragma once

#ifndef SHADERFX_H
#define SHADERFX_H

#include "tcommon.h"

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

//    Forward declarations

class TFilePath;

//=========================================================

// The GPU fxs (tnzstdfxgl, out of stdfx since step 19e of
// doc/nexttoonz_core_noqt.md): the desktop programs that render or read
// scenes link the library and call initStdFxGl() in main(), which makes the
// library load (its flow paint brush declares itself as it loads, as
// stdfx's fxs do: initStdFx()); those that render shader fxs then declare
// them from their interfaces with loadShaderInterfaces().

//! Does nothing: calling it is what links the library.
DVAPI void initStdFxGl();

void DVAPI loadShaderInterfaces(const TFilePath &shaderInterfacesFolder);

//! loadShaderInterfaces() for a program that renders through the engine
//! (nt::EngineConfig::installFxs): makes sure first of what rendering these
//! fxs needs, the "mainScope" object their OpenGL context hangs from, which
//! it makes if the program has not, and throws a TException when there is no
//! QGuiApplication.
void DVAPI installShaderFxs(const TFilePath &shaderInterfacesFolder);

#endif  // SHADERFX_H
