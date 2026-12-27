// What libmypaint paints with every brush of the library, held to one record
// (data/mypaint_strokes.txt): the desktop has the system's libmypaint, which
// reads the brush files itself; the iPad has one compiled in
// (thirdparty/libmypaint/embedded), and our reader (toonz/mypaintbrushfile.h).
// Then the full-colour brush, which paints with it.
//
// The record has each stroke's painted pixels, the sums of their channels and
// a digest of them all. The digests agree on one kind of machine, whoever
// compiled the library; elsewhere the last bits of powf() and the like may
// differ, so only NEXTTOONZ_MYPAINT_EXACT=1 asks for them (tools/full_run.sh
// does), and the sums may be a little off: in a brush of random dabs one more
// or less hangs on such a bit (3 % of two brushes on Linux).
// NEXTTOONZ_MYPAINT_RECORD=<file> writes a new record,
// NEXTTOONZ_MYPAINT_PICTURE=<file> a picture of some of the strokes.

#include "tools_test_env.h"

#include "toonz/mypaintbrushstyle.h"
#include "mypainttoonzbrush.h"
#include "timage_io.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>

using namespace nexttoonz_test;

std::string mybToVersion3(std::string origStr);  // mypaintbrushstyle.cpp

namespace {

const int lx = 180, ly = 110;

struct Painted {
  long long pixels = 0, r = 0, g = 0, b = 0, m = 0;
  std::uint64_t digest = 14695981039346656037ull;  // FNV-1a

  explicit Painted(const TRaster32P &ras) {
    for (int y = 0; y < ras->getLy(); ++y)
      for (int x = 0; x < ras->getLx(); ++x) {
        const TPixel32 p = ras->pixels(y)[x];
        pixels += p.m != 0;
        r += p.r, g += p.g, b += p.b, m += p.m;
        for (int c : {p.r, p.g, p.b, p.m})
          digest = (digest ^ std::uint64_t(c)) * 1099511628211ull;
      }
  }
  Painted() {}
};

std::ostream &operator<<(std::ostream &os, const Painted &p) {
  return os << p.pixels << ' ' << p.r << ' ' << p.g << ' ' << p.b << ' ' << p.m
            << ' ' << p.digest;
}
std::istream &operator>>(std::istream &is, Painted &p) {
  return is >> p.pixels >> p.r >> p.g >> p.b >> p.m >> p.digest;
}

// by their path in the library
std::map<std::string, mypaint::Brush> brushes() {
  std::map<std::string, mypaint::Brush> all;
  const std::filesystem::path root =
      std::filesystem::path(NEXTTOONZ_STUFF_DIR) / "library" /
      "mypaint brushes";
  for (const auto &entry :
       std::filesystem::recursive_directory_iterator(root)) {
    if (entry.path().extension() != ".myb") continue;
    std::ifstream in(entry.path(), std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
    if (text.find("version 2") != std::string::npos) text = mybToVersion3(text);
    const std::string name =
        std::filesystem::relative(entry.path(), root).generic_string();
    EXPECT_TRUE(all[name].fromString(text)) << name;
  }
  return all;
}

// An S, pressed harder and tilted towards its middle, over a grey band so
// that brushes that smudge, erase and lock have something to work on.
TRaster32P stroke(mypaint::Brush brush) {
  TRaster32P ras(lx, ly);
  ras->clear();
  TRect band(60, 0, 100, ly - 1);
  TRaster32P(ras->extract(band))->fill(TPixel32(90, 120, 200, 255));
  brush.setBaseValue(MYPAINT_BRUSH_SETTING_COLOR_H, 0.05f);
  brush.setBaseValue(MYPAINT_BRUSH_SETTING_COLOR_S, 0.8f);
  brush.setBaseValue(MYPAINT_BRUSH_SETTING_COLOR_V, 0.7f);
  RasterController controller;
  ras->lock();
  MyPaintToonzBrush painter(ras, controller, brush, true);
  painter.beginStroke();
  const int n = 40;
  for (int i = 0; i <= n; ++i) {
    const double t = double(i) / n, bow = 4 * t * (1 - t);
    painter.strokeTo(TPointD(15 + 150 * t, 55 + 35 * std::sin(6.28 * t)),
                     0.2 + 0.7 * bow, TPointD(0.4 * bow, -0.3 * t), 0.012);
  }
  painter.endStroke();
  ras->unlock();
  return ras;
}

const char *variable(const char *name) {
  const char *value = std::getenv(name);
  return value && *value ? value : nullptr;
}

void savePicture(const std::map<std::string, mypaint::Brush> &all,
                 const char *path) {
  const int across = 5, down = 6;
  TRaster32P sheet(across * (lx + 4), down * (ly + 4));
  sheet->fill(TPixel32(128, 128, 128));
  int i = 0, n = 0;
  for (const auto &brush : all) {
    if (i++ % (int(all.size()) / (across * down)) || n == across * down)
      continue;
    const TRaster32P ras = stroke(brush.second);
    const TPoint at(n % across * (lx + 4) + 2,
                    (down - 1 - n / across) * (ly + 4) + 2);
    for (int y = 0; y < ly; ++y)
      for (int x = 0; x < lx; ++x) {  // on white; the pixels are premultiplied
        TPixel32 p     = ras->pixels(y)[x];
        const int rest = 255 - p.m;
        sheet->pixels(at.y + y)[at.x + x] =
            TPixel32(std::min(255, p.r + rest), std::min(255, p.g + rest),
                     std::min(255, p.b + rest));
      }
    ++n;
  }
  TImageWriter::save(TFilePath(path), sheet);
}

}  // namespace

TEST(MyPaintStrokes, EveryBrushPaintsWhatItDoesOnTheDesktop) {
  const std::map<std::string, mypaint::Brush> all = brushes();
  ASSERT_GE(all.size(), 270u);

  if (const char *path = variable("NEXTTOONZ_MYPAINT_PICTURE"))
    savePicture(all, path);
  if (const char *path = variable("NEXTTOONZ_MYPAINT_RECORD")) {
    std::ofstream out(path);
    for (const auto &brush : all)
      out << Painted(stroke(brush.second)) << ' ' << brush.first << '\n';
    return;
  }

  const bool exact = variable("NEXTTOONZ_MYPAINT_EXACT");
  std::map<std::string, Painted> record;
  std::ifstream in(std::string(NEXTTOONZ_TOONZLIB_DATA_DIR) +
                   "/mypaint_strokes.txt");
  Painted painted;
  std::string name;
  while (in >> painted && std::getline(in >> std::ws, name))
    record[name] = painted;
  EXPECT_EQ(record.size(), all.size());

  const int band = 41 * ly;
  int changed = 0, different = 0;
  for (const auto &brush : all) {
    const Painted now(stroke(brush.second)), then = record[brush.first];
    changed += now.pixels != band;
    different += now.digest != then.digest;
    if (exact) {
      EXPECT_EQ(now.digest, then.digest) << brush.first << ": " << now;
      continue;
    }
    const auto near = [&](long long a, long long b, double some) {
      EXPECT_NEAR(double(a), double(b), some + 0.05 * double(b))
          << brush.first << ": " << now;
    };
    near(now.pixels, then.pixels, 50);
    near(now.r, then.r, 5000), near(now.g, then.g, 5000);
    near(now.b, then.b, 5000), near(now.m, then.m, 5000);
  }
  EXPECT_GT(changed, 200);  // (the others work on the band alone)
  RecordProperty("different_digests", different);
  std::cout << different << " of " << all.size()
            << " strokes not the record's to the last bit\n";
}

//-----------------------------------------------------------------------------

namespace {

// (Cases with parameters run after all others, in the order of the files:
// these after ToolRecords, whose tools nobody may have used before.)
class PaintsWithMyPaint : public ToolsTest,
                          public ::testing::WithParamInterface<bool> {
public:
  TPalette *palette() const {
    return app().level.getSimpleLevel()->getPalette();
  }
  TRaster32P pixels() const { return TRasterImageP(image())->getRaster(); }

  // The full-colour brush on a drawing, with style 1 of the level's palette:
  // it changes the drawing, and the stroke is undone and made again.
  Painted stroke() {
    use(T_Brush, TTool::RasterImage);
    const Painted before(pixels());
    move(TPointD(-30, -20));
    down(TPointD(-30, -20));
    for (int i = 1; i < 12; ++i) drag(TPointD(-30 + 6 * i, 3 * i - 20));
    up(TPointD(42, 16));
    const Painted after(pixels());
    EXPECT_NE(after.digest, before.digest);
    TUndoManager::manager()->undo();
    EXPECT_EQ(Painted(pixels()).digest, before.digest);
    TUndoManager::manager()->redo();
    EXPECT_EQ(Painted(pixels()).digest, after.digest);
    m_tool->onDeactivate();
    return after;
  }
};

}  // namespace

TEST_P(PaintsWithMyPaint, WithTheFullColourBrush) {
  open("raster_png_basic");
  Painted record;
  if (GetParam()) {
    // one that does not go by the pointer's speed: the tool's clock is real
    auto *style = new TMyPaintBrushStyle(TFilePath(NEXTTOONZ_STUFF_DIR) +
                                         "library" + "mypaint brushes" +
                                         "kaerhon_v1" + "classic_sk.myb");
    EXPECT_NEAR(style->getBrush().getBaseValue(MYPAINT_BRUSH_SETTING_HARDNESS),
                0.68, 1e-6);  // the file has been read
    style->setMainColor(TPixel32(200, 30, 60));
    palette()->setStyle(1, style);
    std::istringstream(
        "57600 6715197 5553134 7714282 13468800 3430635903296525988") >>
        record;
  } else {
    palette()->setStyle(1, TPixel32(200, 30, 60));
    std::istringstream(
        "57600 6687313 5526853 7687149 13468800 "
        "7993244173090840756") >>
        record;
  }
  const Painted painted = stroke();
  EXPECT_NEAR(painted.r, record.r, 5000) << painted;
  EXPECT_NEAR(painted.g, record.g, 5000) << painted;
  EXPECT_NEAR(painted.b, record.b, 5000) << painted;
  if (variable("NEXTTOONZ_MYPAINT_EXACT"))
    EXPECT_EQ(painted.digest, record.digest) << painted;
}

INSTANTIATE_TEST_SUITE_P(, PaintsWithMyPaint, ::testing::Bool(),
                         [](const ::testing::TestParamInfo<bool> &info) {
                           return info.param ? "AMyPaintStyle" : "APlainColour";
                         });
