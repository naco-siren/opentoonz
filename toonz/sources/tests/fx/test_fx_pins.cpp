// The stdfx effects that step 19d of doc/nexttoonz_core_noqt.md changes
// (Qt's value types replaced) and that step 19e touches (the particles'
// OpenGL fallback), each rendered on its own by a TRenderer (step 19c): at
// its default parameters (those neutral by default set, kSettings), a test pattern on every input port, frames 0 and
// 7, 256 x 192 pixels (the particles with no input: their own shapes). The pixels are pinned by checksum, per platform
// (data/fx/pins.<platform>.txt: floating point is not the same on every
// processor), so that any frame that changes is seen; a platform with no
// file yet skips (CI's arm64 Macs until their file is taken from a run).
// The reference scenes cover these effects too, in the A/B renders; three
// of them are in no scene (iwa_TiledParticlesFx and the ino blurs' igs
// code through their own parameters only).

#include <gtest/gtest.h>

#include "toonzlib_test_env.h"

#include "tdoubleparam.h"
#include "tfx.h"
#include "tnotanimatableparam.h"
#include "tparamcontainer.h"
#include "traster.h"
#include "trasterfx.h"
#include "trenderer.h"
#include "ttextservice.h"
#include "tthreadmessage.h"
#include "tvectorrasterizer.h"

#include <atomic>
#include <chrono>
#include <thread>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace {

// A pattern: colour ramps, a hard edge, a transparent corner, changing
// with the frame
class PinPatternFx final : public TRasterFx {
  FX_DECLARATION(PinPatternFx)
public:
  // a finite box, as a column's (an infinite one gives the blurs NaN
  // positions)
  bool doGetBBox(double, TRectD &bBox, const TRenderSettings &) override {
    bBox = TRectD(-160, -120, 160, 120);
    return true;
  }
  bool canHandle(const TRenderSettings &, double) override { return true; }
  std::string getAlias(double frame, const TRenderSettings &) const override {
    return "pinPatternFx" + std::to_string(frame);
  }
  std::string getPluginId() const override { return std::string(); }
  void doCompute(TTile &tile, double frame, const TRenderSettings &) override {
    TRaster32P ras = tile.getRaster();
    if (!ras) return;
    const int f = (int)frame;
    for (int y = 0; y < ras->getLy(); ++y) {
      TPixel32 *p = ras->pixels(y);
      for (int x = 0; x < ras->getLx(); ++x, ++p) {
        const int gx = x + (int)tile.m_pos.x, gy = y + (int)tile.m_pos.y;
        if (gx < -60 && gy < -40) {
          *p = TPixel32(0, 0, 0, 0);
          continue;
        }
        const int r = (gx * 3 + f * 11) & 255, g = (gy * 5) & 255;
        const int b = ((gx ^ gy) + f * 7) & 255;
        *p = (gx > 20) ? TPixel32(r, g, b, 255)
                       : TPixel32(r / 2, g / 2, b / 2, 128);
      }
    }
  }
};

const char *const kFxs[] = {
    "STD_inoRadialBlurFx",       "STD_inoSpinBlurFx",
    "STD_iwa_AdjustExposureFx",  "STD_iwa_BarrelDistortFx",
    "STD_iwa_BokehAdvancedFx",   "STD_iwa_BokehFx",
    "STD_iwa_BokehRefFx",        "STD_iwa_CorridorGradientFx",
    "STD_iwa_FloorBumpFx",       "STD_iwa_FractalNoiseFx",
    "STD_iwa_GlareFx",           "STD_iwa_MotionBlurCompFx",
    "STD_iwa_TiledParticlesFx",  "STD_particlesFx",
    "STD_iwa_SoapBubbleFx",      "STD_iwa_SpinGradientFx",
    "STD_toneCurveFx",
};

// The frame of the fx rendered by a TRenderer (the fx cache it computes in
// exists only inside a render), on the given rectangle
class TilePort final : public TRenderPort {
public:
  TRasterP m_ras;
  std::atomic<bool> m_done{false};
  void onRenderRasterCompleted(const RenderData &rd) override {
    m_ras = rd.m_rasA ? rd.m_rasA->clone() : TRasterP();
  }
  void onRenderFinished(bool) override { m_done = true; }
};

TRaster32P render(const TRasterFxP &fx, double frame, const TRectD &area) {
  TRenderer renderer(1);
  TilePort port;
  port.setRenderArea(area);
  renderer.addPort(&port);
  TRenderSettings rs;
  rs.m_bpp = 32;
  TFxPair pair;
  pair.m_frameA = fx;
  std::vector<TRenderer::RenderData> *rds =
      new std::vector<TRenderer::RenderData>;
  rds->push_back(TRenderer::RenderData(frame, rs, pair));
  renderer.startRendering(rds);
  // the main thread's events until the render ends (its end is posted
  // there), woken now and then
  std::atomic<bool> stop(false);
  std::thread waker([&stop] {
    while (!stop) {
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
      TThread::mainThreadDispatcher()->post([] {});
    }
  });
  TThread::mainThreadDispatcher()->waitUntil([&] { return port.m_done.load(); });
  stop = true;
  waker.join();
  renderer.removePort(&port);
  return port.m_ras;
}

// Parameters that are neutral at their defaults, set so that the effect
// does something
struct Setting {
  const char *fx, *param;
  double value;
};
const Setting kSettings[] = {
    {"STD_iwa_AdjustExposureFx", "scale", 1.5},
    {"STD_iwa_AdjustExposureFx", "offset", 0.25},
    {"STD_iwa_BarrelDistortFx", "distortion", 0.3},
    {"STD_iwa_BarrelDistortFx", "chromaticAberration", 0.2},
    {"STD_iwa_BarrelDistortFx", "vignetteAmount", 0.5},
};

std::string platform() {
#if defined(__APPLE__) && defined(__aarch64__)
  return "macos_arm64";
#elif defined(__APPLE__)
  return "macos";
#elif defined(__linux__)
  return "linux";
#else
  return "";
#endif
}

std::string hashOf(const TRaster32P &ras, long &opaque) {
  unsigned long long h = 1469598103934665603ull;
  opaque               = 0;
  for (int y = 0; y < ras->getLy(); ++y) {
    const TPixel32 *p = ras->pixels(y);
    for (int x = 0; x < ras->getLx(); ++x, ++p) {
      opaque += p->m != 0;
      const unsigned char c[4] = {p->r, p->g, p->b, p->m};
      for (unsigned char v : c) h = (h ^ v) * 1099511628211ull;
    }
  }
  char t[32];
  std::snprintf(t, sizeof t, "%016llx", h);
  return t;
}

}  // namespace

FX_IDENTIFIER(PinPatternFx, "nexttoonzTestPinPatternFx")

TEST(FxPins, EachChangedFxAtItsDefaults) {
  const std::string plat = platform();
  const std::string file = std::string(NEXTTOONZ_TOONZLIB_DATA_DIR) +
                           "/fx/pins." + plat + ".txt";
  if (!std::getenv("NEXTTOONZ_PINNED_WRITE") && !std::ifstream(file).good())
    GTEST_SKIP() << "no pinned file for this platform yet: " << file;
  // vectors (the particles' shapes) on the CPU, as renders are by default
  const bool wasSelected = TVectorRasterizer::isSelected();
  TVectorRasterizer::select(true);

  TRasterFxP pattern = new PinPatternFx;
  std::string out;
  for (const char *id : kFxs) {
    TFx *fx = TFx::create(id);
    ASSERT_TRUE(fx) << id;
    TRasterFxP rfx = fx;
    ASSERT_TRUE(rfx) << id;
    // the pattern on every port; none on the particles' (their own shapes:
    // with a texture at their defaults they take minutes; particles_basic,
    // in the A/B renders, has one)
    const bool particles = std::string(id).find("articles") != std::string::npos;
    for (int i = 0; i < (particles ? 0 : fx->getInputPortCount()); ++i)
      fx->getInputPort(i)->setFx(pattern.getPointer());
    for (const Setting &set : kSettings) {
      if (std::string(set.fx) != id) continue;
      TDoubleParam *param =
          dynamic_cast<TDoubleParam *>(fx->getParams()->getParam(set.param));
      ASSERT_TRUE(param) << id << " " << set.param;
      param->setDefaultValue(set.value);
    }
    for (double frame : {0.0, 7.0}) {
      const auto start = std::chrono::steady_clock::now();
      TRaster32P ras = render(rfx, frame, TRectD(-128, -96, 128, 96));
      std::fprintf(stderr, "%s frame %d: %.0f ms\n", id, (int)frame,
                   std::chrono::duration<double, std::milli>(
                       std::chrono::steady_clock::now() - start)
                       .count());
      ASSERT_TRUE(ras) << id;
      long opaque;
      const std::string h = hashOf(ras, opaque);
      std::string result =
          h + " (" + std::to_string(opaque) + " not transparent)";
#if defined(__GNUC__) && !defined(__clang__)
      // The order in which the tiles take off depends on the compiler (known
      // issue 105): Iwa_Particles_Engine::initParticleOrigins() draws two
      // random numbers in the arguments of one call, which GCC evaluates from
      // right to left and Clang from left to right. Every other line of the
      // files is the same for both. At frame 0 the tiles are still in place.
      if (std::string(id) == "STD_iwa_TiledParticlesFx" && frame == 7) {
        EXPECT_EQ(result, "83b330e9b00333ed (17646 not transparent)")
            << id << " frame 7, as GCC makes it";
        result = "c94b4bb7263790f1 (17459 not transparent)";  // as in the files
      }
#endif
      out += std::string(id) + " frame " + std::to_string((int)frame) + ": " +
             result + "\n";
    }
  }
  TVectorRasterizer::select(wasSelected);
  nexttoonz_test::expectPinnedText("fx", "pins." + plat, out);
}

// Known issue 19: the line blur was left out of debug builds (its file was
// inside #ifdef NDEBUG, for no reason found), so a scene with it did not
// load there. It is in every build now, and renders the pattern; the
// sanitizer job's debug build runs this with its assertions.
TEST(FxPins, TheLineBlurIsInEveryBuild) {
  TFx *fx = TFx::create("STD_inoLineBlurFx");
  ASSERT_TRUE(fx);
  TRasterFxP rfx = fx;
  ASSERT_TRUE(rfx);
  TRasterFxP pattern = new PinPatternFx;
  ASSERT_EQ(fx->getInputPortCount(), 1);
  fx->getInputPort(0)->setFx(pattern.getPointer());
  TRaster32P ras = render(rfx, 0.0, TRectD(-128, -96, 128, 96));
  ASSERT_TRUE(ras);
  long opaque;
  hashOf(ras, opaque);
  EXPECT_GT(opaque, 0);
}

// The glare fx with an iris it draws itself (its default is a picture on its
// Iris port, above): each shape, outlined and filled, as the filter's
// preview and as a render. Pinned with the Qt code that drew it before step
// 19f (data/fx/glare.<platform>.txt).
TEST(FxPins, GlareWithADrawnIris) {
  const std::string plat = platform();
  const std::string file =
      std::string(NEXTTOONZ_TOONZLIB_DATA_DIR) + "/fx/glare." + plat + ".txt";
  if (!std::getenv("NEXTTOONZ_PINNED_WRITE") && !std::ifstream(file).good())
    GTEST_SKIP() << "no pinned file for this platform yet: " << file;
  if (!TTextService::service())
    GTEST_SKIP() << "no service to draw the iris (the build without Qt)";
  TRasterFxP pattern = new PinPatternFx;
  std::string out;
  TRasterFxP rfx = TFx::create("STD_iwa_GlareFx");
  ASSERT_TRUE(rfx);
  rfx->getInputPort(0)->setFx(pattern.getPointer());
  auto set = [&](const char* name, double value) {
    TParam* param = rfx->getParams()->getParam(name);
    if (auto* d = dynamic_cast<TDoubleParam*>(param))
      d->setDefaultValue(value);
    else if (auto* e = dynamic_cast<TIntEnumParam*>(param))
      e->setValue((int)value);
    else
      ADD_FAILURE() << name;
  };
  set("size", 60);
  set("irisSymmetry", 0.6);
  set("intensity", 2);
  for (int mode : {0, 1})           // preview, render
    for (int shape : {1, 2, 3, 4})  // square, hexagon, octagon, gear
      for (int look : {1, 3}) {     // outlined, filled
        set("renderMode", mode);
        set("irisMode", shape);
        set("irisAppearance", look);
        TRaster32P ras = render(rfx, 0, TRectD(-128, -96, 128, 96));
        ASSERT_TRUE(ras);
        long opaque;
        const std::string h = hashOf(ras, opaque);
        out += "mode " + std::to_string(mode) + " shape " +
               std::to_string(shape) + " look " + std::to_string(look) + ": " +
               h + " (" + std::to_string(opaque) + " not transparent)\n";
      }
  nexttoonz_test::expectPinnedText("fx", "glare." + plat, out);
}
