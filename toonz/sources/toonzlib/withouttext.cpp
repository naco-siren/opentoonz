// What a render leaves out without a text service (toonz/withouttext.h,
// step 18c of doc/nexttoonz_core_noqt.md, decision Q18-A).

#include "toonz/withouttext.h"

#include "tmessage.h"
#include "ttranslatabletext.h"

void WithoutText::report(int what) {
  if (what & Board)
    reportWarning(TTranslatableText(
        "WithoutText",
        QT_TRANSLATE_NOOP("WithoutText",
                          "The clapperboard was left out: without a text "
                          "service it cannot be drawn.")));
  if (what & FrameNumbers)
    reportWarning(TTranslatableText(
        "WithoutText",
        QT_TRANSLATE_NOOP("WithoutText",
                          "The frame numbers were left out: without a text "
                          "service they cannot be drawn.")));
}

void WithoutText::OncePerRender::report(int what) {
  const int fresh = what & ~m_said.fetch_or(what);
  if (fresh) WithoutText::report(fresh);
}
