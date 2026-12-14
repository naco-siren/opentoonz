#include "toonz/renderframes.h"

#include "tutil.h"

//-----------------------------------------------------------------------------

bool clampRenderRange(int &r0, int &r1, int frameCount) {
  // the whole scene
  if (r0 == 0 && r1 == -1) r1 = frameCount - 1;
  if (r0 < 0) r0 = 0;
  if (r1 >= frameCount) r1 = frameCount - 1;
  return r0 <= r1;
}

//-----------------------------------------------------------------------------

RenderFrames applicationRenderFrames(int r0, int r1, int step,
                                     double stretchFrom, double stretchTo) {
  const double timeStretchFactor = stretchTo / stretchFrom;
  const double stepd             = step / timeStretchFactor;

  const int stretchedR0 = tfloor(r0 * timeStretchFactor);
  const int stretchedR1 = tceil((r1 + 1) * timeStretchFactor) - 1;

  const int numFrames = (stretchedR1 - stretchedR0) / step + 1;

  RenderFrames frames;
  frames.m_halfFrame = 0.5 / timeStretchFactor;
  // added up, not multiplied: these are the numbers the frames always had
  double r = stretchedR0 / timeStretchFactor;
  for (int i = 0; i < numFrames; ++i, r += stepd) frames.m_frames.push_back(r);
  return frames;
}
