#pragma once

#ifndef FXPLACEHOLDER_H
#define FXPLACEHOLDER_H

// Fx placeholders (step 19e of doc/nexttoonz_core_noqt.md, Q19-B (a)): a
// program that does not have some fxs (the GPU fxs, which are in the
// desktop's stdfxgl library since 19e; the ones made with OpenCV where
// there is none) reads scenes that use them all the same. Each such fx is
// loaded as a placeholder that keeps its parameters as they are in the file
// (unread), its ports and their connections, its name and attributes, and
// writes them all back unchanged; it renders nothing (transparent) and says
// so once in each render.
//
// The programs without those fxs call install() once, after initStdFx().
// The desktop programs install stdfxgl and never call it: a fx they cannot
// make still fails to load there, as before.

#include "tcommon.h"

#include <string>

class TFx;

#undef DVAPI
#undef DVVAR
#ifdef TNZSTDFX_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

namespace FxPlaceholders {

//! From now on, a scene's fx of one of these types that no library declares
//! loads as a placeholder: the shader fxs ("SHADER_" and the interface's
//! name), the flow paint brush, the bloom and the lazy brush. Returns
//! whether this call installed them (the first one).
DVAPI bool install();

//! Whether \p fx is a placeholder.
DVAPI bool isPlaceholder(const TFx* fx);

}  // namespace FxPlaceholders

#endif  // FXPLACEHOLDER_H
