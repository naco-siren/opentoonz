// What a program without OpenGL leaves out (toonz/withoutopengl.h, step
// 17.1d of doc/nexttoonz_core_noqt.md, decision Q17.1-C).

#include "toonz/withoutopengl.h"

#include "tmessage.h"
#include "trenderer.h"
#include "ttranslatabletext.h"

#include <map>
#include <mutex>

namespace {

// The thing left out, for "%1 was left out ...".
TTranslatableText whatText(int bit) {
  switch (bit) {
  case WithoutOpenGl::Plastic:
    return TTranslatableText("WithoutOpenGl",
                             QT_TRANSLATE_NOOP("WithoutOpenGl",
                                               "A Plastic deformation"));
  case WithoutOpenGl::Mesh:
    return TTranslatableText(
        "WithoutOpenGl",
        QT_TRANSLATE_NOOP("WithoutOpenGl", "The display of a mesh"));
  case WithoutOpenGl::Mask:
    return TTranslatableText("WithoutOpenGl",
                             QT_TRANSLATE_NOOP("WithoutOpenGl", "A mask"));
  case WithoutOpenGl::ColorMask:
    return TTranslatableText(
        "WithoutOpenGl",
        QT_TRANSLATE_NOOP("WithoutOpenGl", "The colour channels' mask"));
  case WithoutOpenGl::GuidedDrawing:
    return TTranslatableText(
        "WithoutOpenGl", QT_TRANSLATE_NOOP("WithoutOpenGl", "Guided drawing"));
  case WithoutOpenGl::VectorStyle:
    return TTranslatableText(
        "WithoutOpenGl",
        QT_TRANSLATE_NOOP("WithoutOpenGl", "A vector style"));
  case WithoutOpenGl::Autoclose:
    return TTranslatableText(
        "WithoutOpenGl",
        QT_TRANSLATE_NOOP("WithoutOpenGl", "The autoclose gaps"));
  case WithoutOpenGl::NoContext:
    return TTranslatableText("WithoutOpenGl",
                             QT_TRANSLATE_NOOP("WithoutOpenGl", "Everything"));
  case WithoutOpenGl::PlasticFx:
    return TTranslatableText(
        "WithoutOpenGl",
        QT_TRANSLATE_NOOP("WithoutOpenGl", "A Plastic deformer's output"));
  case WithoutOpenGl::VectorLevel:
    return TTranslatableText(
        "WithoutOpenGl",
        QT_TRANSLATE_NOOP("WithoutOpenGl", "A frame of a vector level"));
  case WithoutOpenGl::ParticleShape:
    return TTranslatableText(
        "WithoutOpenGl",
        QT_TRANSLATE_NOOP("WithoutOpenGl", "A particle's default shape"));
  case WithoutOpenGl::ToolStroke:
  default:
    return TTranslatableText("WithoutOpenGl",
                             QT_TRANSLATE_NOOP("WithoutOpenGl", "A stroke"));
  }
}

void reportEach(int what) {
  for (int bit = 1; bit <= WithoutOpenGl::ParticleShape; bit <<= 1)
    if (what & bit)
      reportWarning(
          TTranslatableText(
              "WithoutOpenGl",
              QT_TRANSLATE_NOOP("WithoutOpenGl",
                                "%1 was left out: without OpenGL it cannot "
                                "be drawn.")),
          {whatText(bit)});
}

}  // namespace

void WithoutOpenGl::report(int what) { reportEach(what); }

void WithoutOpenGl::reportInRender(int what) {
  // what each render reported already (renders end; only the last few are
  // kept)
  static std::mutex mutex;
  static std::map<unsigned long, int> reported;
  const unsigned long renderId = TRenderer::renderId();
  int fresh;
  {
    std::lock_guard<std::mutex> lock(mutex);
    int &done = reported[renderId];
    fresh     = what & ~done;
    done |= what;
    while (reported.size() > 16) reported.erase(reported.begin());
  }
  if (fresh) reportEach(fresh);
}
