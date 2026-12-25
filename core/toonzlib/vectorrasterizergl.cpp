// toonzlib's OpenGL fallbacks for vector drawings, as installed
// (toonz/vectorrasterizergl.h, step 17.1e of doc/nexttoonz_core_noqt.md).

#include "toonz/vectorrasterizergl.h"

#include <atomic>

namespace {
std::atomic<const VectorRasterizerGl *> installed{nullptr};
}

const VectorRasterizerGl *setVectorRasterizerGl(const VectorRasterizerGl *gl) {
  return installed.exchange(gl);
}

const VectorRasterizerGl *vectorRasterizerGl() { return installed.load(); }
