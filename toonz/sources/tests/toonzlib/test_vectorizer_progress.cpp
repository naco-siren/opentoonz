// What VectorizerCore tells while it works, and its cancel (step 17a of
// doc/nexttoonz_core_noqt.md, for 17c, which turns the signal into a
// listener and the slot into a method): the progress sequence of a
// centerline and an outline vectorization of the same drawing, and a
// cancel asked for from inside the progress, which takes effect at once
// (the interface connects the cancel directly, from the thread the
// vectorizer runs on). Compared with data/vectorizer/progress.txt.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "timage_io.h"
#include "tpalette.h"
#include "trasterimage.h"
#include "tvectorimage.h"
#include "toonz/tcenterlinevectorizer.h"
#include "toonz/vectorizerparameters.h"

#include <QMetaObject>
#include <QObject>

#include <functional>
#include <sstream>
#include <string>

using nexttoonz_test::expectPinnedText;

namespace {

TImageP drawing() {
  TImageP img;
  TImageReader::load(
      nexttoonz_test::fixturePath("drawings/card_main.0001.png"), img);
  return img;
}

// Runs the vectorization with a progress listener; cancelAt > 0 cancels
// when that many partials have been told.
std::string run(VectorizerConfiguration &c, int cancelAt) {
  VectorizerCore core;
  std::ostringstream s;
  int told = 0;
  QObject::connect(&core, &VectorizerCore::partialDone,
                   [&](int current, int total) {
                     s << " " << current << "/" << total;
                     if (++told == cancelAt)
                       QMetaObject::invokeMethod(&core, "onCancel",
                                                 Qt::DirectConnection);
                   });
  TPaletteP palette = new TPalette();
  TVectorImageP vi  = core.vectorize(drawing(), c, palette.getPointer());
  s << " | canceled " << core.isCanceled() << ", strokes "
    << (vi ? int(vi->getStrokeCount()) : -1);
  return s.str();
}

}  // namespace

TEST(VectorizerProgress, TellsAndCancels) {
  ASSERT_TRUE(drawing());
  std::ostringstream s;
  {
    CenterlineConfiguration c;
    s << "centerline:" << run(c, 0) << "\n";
    s << "centerline, cancel at 2:" << run(c, 2) << "\n";
  }
  {
    NewOutlineConfiguration c;
    s << "outline:" << run(c, 0) << "\n";
    s << "outline, cancel at 1:" << run(c, 1) << "\n";
  }
  expectPinnedText("vectorizer", "progress", s.str());
}
