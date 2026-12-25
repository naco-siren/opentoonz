#pragma once

#ifndef RENDERFRAMES_INCLUDED
#define RENDERFRAMES_INCLUDED

#include "tcommon.h"

#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//! The frames of the scene that the application's Render command computes
//! (moved out of toonz/rendercommand.cpp in step 20.1a of
//! doc/nexttoonz_core_noqt.md, the arithmetic unchanged). tcomposer takes
//! others when the scene is time stretched (known issue 104).
struct RenderFrames {
  //! In the scene's frames, from 0; fractional with a time stretch.
  std::vector<double> m_frames;
  //! How much later than a frame its second one is: of the second field,
  //! and of a stereoscopic render's right eye.
  double m_halfFrame = 0.5;
};

//! The range of the output settings (from 0; 0 and -1: the whole scene) in a
//! scene of \p frameCount frames. False: there is nothing to render.
DVAPI bool clampRenderRange(int &r0, int &r1, int frameCount);

//! \p r0 and \p r1 as clampRenderRange() leaves them, in the scene's frames;
//! every \p step th of the stretched frames.
DVAPI RenderFrames applicationRenderFrames(int r0, int r1, int step,
                                           double stretchFrom,
                                           double stretchTo);

#endif
