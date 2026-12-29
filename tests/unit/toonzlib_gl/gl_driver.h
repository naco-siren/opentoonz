#pragma once

// Whose OpenGL draws here, for the tests that allow or record something else
// for one of them.

#include "tgl.h"

#include <QOffscreenSurface>
#include <QOpenGLContext>

#include <cstring>

namespace nexttoonz_test {

// The Mac that runs these tests (tools/brix)
inline bool isIntelOnMac() {
#ifdef __APPLE__
  QOffscreenSurface surface;
  surface.create();
  QOpenGLContext context;
  if (!context.create() || !context.makeCurrent(&surface)) return false;
  const GLubyte *renderer = glGetString(GL_RENDERER);
  const bool isIntel =
      renderer &&
      std::strstr(reinterpret_cast<const char *>(renderer), "Intel");
  context.doneCurrent();
  return isIntel;
#else
  return false;
#endif
}

}  // namespace nexttoonz_test
