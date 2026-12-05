#pragma once

#ifndef WITHOUTTEXT_H
#define WITHOUTTEXT_H

// What toonzlib leaves out of a render without a text service (ttextservice.h;
// the build without Qt, until a program sets one): the clapperboard and the
// frame numbers (step 18c of doc/nexttoonz_core_noqt.md, decision Q18-A).
// The desktop has Qt's service and draws them as before; without one they
// are skipped and said so with reportWarning(), once per reason in each
// render.

#include "tcommon.h"

#include <atomic>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

namespace WithoutText {

//! What was left out (bits).
enum What : int {
  Nothing      = 0,
  Board        = 1 << 0,  //!< the clapperboard's frames
  FrameNumbers = 1 << 1   //!< the scene and frame numbers on the frames
};

//! Says what \p what (a set of What) left out, each reason, every call.
DVAPI void report(int what);

//! What one render has said: each reason once.
class DVAPI OncePerRender {
  std::atomic<int> m_said{0};

public:
  void report(int what);
};

}  // namespace WithoutText

#endif
