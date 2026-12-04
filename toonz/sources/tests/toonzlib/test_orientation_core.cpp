// What the core takes from the xsheet orientations (step 17a of
// doc/nexttoonz_core_noqt.md, for 17f, which leaves the layout in toonzqt
// and the core a table of the numbers it uses, Q17-E): every dimension of
// both orientations, the column fans TXsheet keeps per orientation, and the
// per-pixel waveform TXshSoundLevel keeps per orientation. Compared with
// data/orientation/*.txt. Since 17f the core's orientations are the built-in
// ones here (no provider is set); BuiltInIsTheInterfaces compares them with
// toonzqt's, item by item.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "orientation.h"
#include "toonz/orientationcore.h"
#include "tnzsound.h"
#include "tsound.h"
#include "tstream.h"
#include "tsystem.h"
#include "toonz/columnfan.h"
#include "toonz/toonzscene.h"
#include "toonz/txsheet.h"
#include "toonz/txshsoundlevel.h"

#include <QString>

#include <cstdio>
#include <memory>
#include <sstream>
#include <mutex>
#include <string>

using nexttoonz_test::expectPinnedText;

namespace {

const char *dimensionName(PredefinedDimension d) {
  switch (d) {
  case PredefinedDimension::LAYER: return "LAYER";
  case PredefinedDimension::FRAME: return "FRAME";
  case PredefinedDimension::INDEX: return "INDEX";
  case PredefinedDimension::SOUND_AMPLITUDE: return "SOUND_AMPLITUDE";
  case PredefinedDimension::FRAME_LABEL_ALIGN: return "FRAME_LABEL_ALIGN";
  case PredefinedDimension::ONION_TURN: return "ONION_TURN";
  case PredefinedDimension::QBOXLAYOUT_DIRECTION: return "QBOXLAYOUT_DIRECTION";
  case PredefinedDimension::CENTER_ALIGN: return "CENTER_ALIGN";
  case PredefinedDimension::CAMERA_LAYER: return "CAMERA_LAYER";
  case PredefinedDimension::SCALE_THRESHOLD: return "SCALE_THRESHOLD";
  case PredefinedDimension::FRAME_AREA_EXPANSION: return "FRAME_AREA_EXPANSION";
  }
  return "?";
}

// The names the pinned files were written with (Orientation::name()).
std::string name(const OrientationCore *o) {
  return o->dimension(PredefinedDimension::INDEX) == 0 ? "TopToBottom"
                                                       : "LeftToRight";
}

std::string fan(const ColumnFan *f, int columns) {
  std::ostringstream s;
  for (int c = -1; c < columns; ++c)
    s << " " << c << (f->isActive(c) ? "" : "(folded)") << "@"
      << f->colToLayerAxis(c);
  s << " |";
  for (int p = -40; p < 600; p += 37) s << " " << p << ">" << f->layerAxisToCol(p);
  return s.str();
}

}  // namespace

TEST(OrientationCore, Dimensions) {
  std::ostringstream s;
  for (const OrientationCore *o : OrientationsCore::all()) {
    s << name(o) << "\n";
    for (int d = int(PredefinedDimension::LAYER);
         d <= int(PredefinedDimension::FRAME_AREA_EXPANSION); ++d)
      s << "  " << dimensionName(PredefinedDimension(d)) << " "
        << o->dimension(PredefinedDimension(d)) << "\n";
  }
  s << "COUNT " << OrientationsCore::COUNT << "\n";
  s << "topToBottom " << name(OrientationsCore::topToBottom())
    << ", leftToRight " << name(OrientationsCore::leftToRight()) << "\n";
  expectPinnedText("orientation", "dimensions", s.str());
}

TEST(OrientationCore, ColumnFans) {
  std::unique_ptr<ToonzScene> scene(new ToonzScene());
  TXsheet *xsh = scene->getXsheet();
  std::ostringstream s;
  auto all = [&](const std::string &step) {
    s << "> " << step << "\n";
    for (const OrientationCore *o : OrientationsCore::all())
      s << "  " << name(o) << ":"
        << fan(xsh->getColumnFan(o), 8) << "\n";
  };
  all("new");
  xsh->getColumnFan(OrientationsCore::topToBottom())->deactivate(2);
  xsh->getColumnFan(OrientationsCore::topToBottom())->deactivate(3);
  xsh->getColumnFan(OrientationsCore::topToBottom())->deactivate(-1);
  all("fold 2, 3 and the camera column (in top to bottom)");
  xsh->getColumnFan(OrientationsCore::leftToRight())->activate(3);
  all("unfold 3 (in the other)");

  // saved and loaded
  const TFilePath file =
      nexttoonz_test::makeScratchDir("orientation_fans") + "fan.xml";
  {
    TOStream os(file);
    xsh->getColumnFan(OrientationsCore::topToBottom())->saveData(os);
  }
  ColumnFan loaded;
  {
    TIStream is(file);
    loaded.loadData(is);
  }
  s << "> loaded (before dimensions):" << fan(&loaded, 8) << "\n";
  loaded.setDimensions(
      OrientationsCore::topToBottom()->dimension(PredefinedDimension::LAYER),
      OrientationsCore::topToBottom()->dimension(PredefinedDimension::CAMERA_LAYER));
  s << "> loaded, top to bottom's dimensions:" << fan(&loaded, 8) << "\n";
  expectPinnedText("orientation", "columnfans", s.str());
}

TEST(OrientationCore, SoundWaveformPerPixel) {
  static std::once_flag soundIo;
  std::call_once(soundIo, initSoundIo);  // the wav reader
  TXshSoundLevel level(L"tone");
  level.setFrameRate(24);
  level.loadSoundTrack(nexttoonz_test::fixturePath("extras/tone_440hz.wav"));
  ASSERT_TRUE(level.getSoundTrack());
  std::ostringstream s;
  s << "frameSoundCount " << level.getFrameSoundCount() << ", samplePerFrame "
    << level.getSamplePerFrame() << "\n";
  for (const OrientationCore *o : OrientationsCore::all()) {
    s << name(o) << "\n";
    for (int p = 0; p < 400; p += 3) {
      DoublePair v(-1234.5, -1234.5);
      level.getValueAtPixel(o, p, v);
      char line[96];
      std::snprintf(line, sizeof line, "  %d %.17g %.17g\n", p, v.first,
                    v.second);
      s << line;
    }
  }
  expectPinnedText("orientation", "soundwaveform", s.str());
}

// The built-in table (toonzlib/orientationcore.cpp) and toonzqt's layouts
// (orientation.cpp, the default layout) are two copies of the same numbers:
// they must not drift apart (decision Q17-E, step 17f).
TEST(OrientationCore, BuiltInIsTheInterfaces) {
  const std::vector<const OrientationCore *> &builtIn =
      OrientationsCore::builtIn();
  const std::vector<const Orientation *> &qt = Orientations::all();
  ASSERT_EQ(builtIn.size(), qt.size());
  ASSERT_EQ(size_t(OrientationsCore::COUNT), qt.size());
  // by value: ASSERT_EQ binds references, and the two constants have no
  // definition out of their classes
  const int coreCount = OrientationsCore::COUNT, qtCount = Orientations::COUNT;
  ASSERT_EQ(coreCount, qtCount);
  for (size_t i = 0; i < qt.size(); ++i) {
    EXPECT_EQ(name(builtIn[i]), qt[i]->name().toStdString());
    for (int d = int(PredefinedDimension::LAYER);
         d <= int(PredefinedDimension::FRAME_AREA_EXPANSION); ++d)
      EXPECT_EQ(builtIn[i]->dimension(PredefinedDimension(d)),
                qt[i]->dimension(PredefinedDimension(d)))
          << qt[i]->name().toStdString() << " "
          << dimensionName(PredefinedDimension(d));
  }
}
