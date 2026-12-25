#pragma once

#ifndef WITHOUTTEXT_H
#define WITHOUTTEXT_H

// What toonzlib leaves out of a render without a text service (ttextservice.h;
// the build without Qt, until a program sets one): the clapperboard and the
// frame numbers (step 18c of doc/nexttoonz_core_noqt.md, decision Q18-A),
// stdfx's text and time code fxs, and its glare fx when
// it draws the iris itself (step 19f).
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
  FrameNumbers = 1 << 1,  //!< the scene and frame numbers on the frames
  TextFx       = 1 << 2,  //!< a text fx's text (step 19f)
  TimeCodeFx   = 1 << 3,  //!< a time code fx's time code (step 19f)
  GlareIris    = 1 << 4   //!< a glare fx with a drawn iris (step 19f)
};

//! Says what \p what (a set of What) left out, each reason, every call.
DVAPI void report(int what);

//! The same, once per reason in each render of TRenderer (renderId()), for
//! what fx computations leave out (the text fxs, step 19f).
DVAPI void reportInRender(int what);

//! What one render has said: each reason once.
class DVAPI OncePerRender {
  std::atomic<int> m_said{0};

public:
  void report(int what);
};

}  // namespace WithoutText

#endif
