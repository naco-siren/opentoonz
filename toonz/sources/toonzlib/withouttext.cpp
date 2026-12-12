// What a render leaves out without a text service (toonz/withouttext.h,
// step 18c of doc/nexttoonz_core_noqt.md, decision Q18-A).

#include "toonz/withouttext.h"

#include "tmessage.h"
#include "trenderer.h"
#include "ttranslatabletext.h"

#include <map>
#include <mutex>

void WithoutText::report(int what) {
  if (what & Board)
    reportWarning(TTranslatableText(
        "WithoutText",
        QT_TRANSLATE_NOOP("WithoutText",
                          "The clapperboard was left out: without a text "
                          "service it cannot be drawn.")));
  if (what & TextFx)
    reportWarning(TTranslatableText(
        "WithoutText",
        QT_TRANSLATE_NOOP("WithoutText",
                          "A text effect's text was left out: without a "
                          "text service it cannot be drawn.")));
  if (what & TimeCodeFx)
    reportWarning(TTranslatableText(
        "WithoutText",
        QT_TRANSLATE_NOOP("WithoutText",
                          "A time code effect's time code was left out: "
                          "without a text service it cannot be drawn.")));
  if (what & GlareIris)
    reportWarning(TTranslatableText(
        "WithoutText",
        QT_TRANSLATE_NOOP("WithoutText",
                          "A glare effect was left out: without a drawing "
                          "service its iris cannot be drawn.")));
  if (what & FrameNumbers)
    reportWarning(TTranslatableText(
        "WithoutText",
        QT_TRANSLATE_NOOP("WithoutText",
                          "The frame numbers were left out: without a text "
                          "service they cannot be drawn.")));
}

void WithoutText::reportInRender(int what) {
  // what each render reported already (renders end; only the last few are
  // kept), as WithoutOpenGl::reportInRender()
  static std::mutex mutex;
  static std::map<unsigned long, int> reported;
  const unsigned long renderId = TRenderer::renderId();
  int fresh;
  {
    std::lock_guard<std::mutex> lock(mutex);
    int& done = reported[renderId];
    fresh     = what & ~done;
    done |= what;
    while (reported.size() > 16) reported.erase(reported.begin());
  }
  if (fresh) WithoutText::report(fresh);
}

void WithoutText::OncePerRender::report(int what) {
  const int fresh = what & ~m_said.fetch_or(what);
  if (fresh) WithoutText::report(fresh);
}
