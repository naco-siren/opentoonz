// The scenes with effects that the iPad demo shell renders in its "Fx"
// segment (ios_demo, step 19h of doc/nexttoonz_core_noqt.md), rendered the
// same way: the engine API, pixel buffers, one thread. The frames' hashes
// are pinned (data/fx_frames.<platform>.txt) and the same with Qt and
// without, but for the shader fxs, which OpenGL draws with Qt and the CPU
// without (step 9 of doc/nexttoonz_phase3_canvas.md), and the fx the build
// without Qt does not have (OpenCV's bloom: a placeholder there); these are
// neither pinned nor compared. The bloom is left out with one warning a
// render, and nothing else is. Without Qt the shader fxs' frames are
// compared with the golden ones, OpenGL's on Linux.
//
// With NEXTTOONZ_FX_DUMP=<folder> every frame, those too, is written there
// as <scene>_<frame>.rgba, for tools/ios/compare_fx.sh.

#include "engine_test_env.h"

#include "engine/ntpixelbuffer.h"
#include "engine/ntrenderjob.h"

#include "timage_io.h"
#include "tmessage.h"
#include "trasterimage.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using engine_test::engine;
using engine_test::project;

namespace {

struct FxScene {
  const char *name;
  std::set<int> desktopOnly;         // frames with a shader or OpenCV fx
  std::vector<std::string> leftOut;  // those fxs, without Qt
};
// the shell's, in its order (ios_demo/main.mm)
const FxScene kScenes[] = {
    {"fx_blur_over_colorcard", {}, {}},
    {"particles_basic", {}, {}},
    {"fx_sweep_iwa_a", {3}, {"STD_iwa_BloomFx"}},
    {"shader_fx", {1, 2, 3, 4, 5, 6, 7, 8}, {}},
};

struct Kept {
  std::map<int, std::string> hashes;
  std::string scene, folder;
};

void keep(void *context, const nt::FrameReport &report) {
  Kept &kept = *static_cast<Kept *>(context);
  if (!report.buffer) {
    ADD_FAILURE() << kept.scene << " frame " << report.frame << ": "
                  << report.message << " " << report.noBuffer;
    return;
  }
  kept.hashes[report.frame] = report.bufferPixels;
  if (kept.folder.empty()) return;
  std::ofstream f(kept.folder + "/" + kept.scene + "_" +
                      std::to_string(report.frame) + ".rgba",
                  std::ios::binary);
  const nt::PixelBuffer &b = *report.buffer;
  for (int y = 0; y < b.height; ++y)
    f.write(reinterpret_cast<const char *>(b.data + y * b.stride),
            std::streamsize(b.width) * 4);
}

std::mutex g_warningsMutex;
std::vector<std::string> g_warnings;
void keepWarnings(const TMessage &m) {
  std::lock_guard<std::mutex> lock(g_warningsMutex);
  if (m.level != TMessage::Info) g_warnings.push_back(messagePlainText(m));
}

#ifndef NEXTTOONZ_WITH_QT
struct Golden {
  std::string scene;
  double most  = 0;  // the share of pixels that may differ by more than 2
  int compared = 0;
};

void compareWithGolden(void *context, const nt::FrameReport &report) {
  Golden &golden = *static_cast<Golden *>(context);
  ASSERT_TRUE(report.buffer) << report.message;
  char name[16];
  std::snprintf(name, sizeof(name), ".%04d.png", report.frame);
  TImageReaderP reader(TFilePath(std::string(NEXTTOONZ_GOLDEN_DIR) + "/" +
                                 golden.scene + "/" + golden.scene + name));
  TRasterImageP image = reader->load();
  ASSERT_TRUE(image);
  TRaster32P ras           = image->getRaster();
  const nt::PixelBuffer &b = *report.buffer;
  ASSERT_TRUE(ras && ras->getLx() == b.width && ras->getLy() == b.height);
  int differ = 0;
  for (int y = 0; y < b.height; ++y) {
    const std::uint8_t *in = b.data + y * b.stride;
    const TPixel32 *pix    = ras->pixels(b.height - 1 - y);
    for (int x = 0; x < b.width; ++x, in += 4, ++pix)
      differ += std::abs(in[0] - pix->r) > 2 || std::abs(in[1] - pix->g) > 2 ||
                std::abs(in[2] - pix->b) > 2 || std::abs(in[3] - pix->m) > 2;
  }
  const double share = double(differ) / (b.width * b.height);
  std::cout << golden.scene << " " << report.frame << ": " << share * 100
            << "% differ\n";
  EXPECT_LE(share, golden.most) << report.frame;
  ++golden.compared;
}
#endif

std::string platform() {
#if defined(__APPLE__) && defined(__aarch64__)
  return "macos_arm64";
#elif defined(__APPLE__)
  return "macos";
#elif defined(__linux__)
  return "linux";
#else
  return "other";
#endif
}

}  // namespace

TEST(FxFrames, TheDemoShellsScenes) {
  const char *folder = std::getenv("NEXTTOONZ_FX_DUMP");
  std::string out;
  for (const FxScene &fx : kScenes) {
    SCOPED_TRACE(fx.name);
    nt::Status status;
    std::unique_ptr<nt::Scene> scene(engine()->openScene(
        (project() + "/scenes/" + fx.name + ".tnz").c_str(), &status));
    ASSERT_TRUE(scene) << status.message();
    std::unique_ptr<nt::RenderJob> job(scene->newRenderJob(nullptr, &status));
    ASSERT_TRUE(job) << status.message();
    Kept kept;
    kept.scene  = fx.name;
    kept.folder = folder ? folder : "";
    job->setOutput(nt::Output::buffers);
    job->setThreadCount(nt::threadsSingle);
    job->setFrameCallback(&keep, &kept);
    g_warnings.clear();
    TMessageSink sink = setMessageSink(&keepWarnings);
    status            = job->run();
    setMessageSink(sink);
    EXPECT_TRUE(status.ok()) << status.message();
#ifdef NEXTTOONZ_WITH_QT
    // (a machine without OpenGL shaders says so for the shader fxs)
    for (const std::string &w : g_warnings)
      EXPECT_EQ(w.find("was left out"), std::string::npos) << w;
#else
    std::sort(g_warnings.begin(), g_warnings.end());
    EXPECT_EQ(g_warnings.size(), fx.leftOut.size());
    for (size_t i = 0; i < std::min(g_warnings.size(), fx.leftOut.size()); ++i)
      EXPECT_NE(g_warnings[i].find(fx.leftOut[i]), std::string::npos)
          << g_warnings[i];
#endif
    EXPECT_FALSE(kept.hashes.empty());
    for (const auto &h : kept.hashes)
      if (!fx.desktopOnly.count(h.first))
        out += std::string(fx.name) + " " + std::to_string(h.first) + " " +
               h.second + "\n";
  }

  const std::string path = std::string(NEXTTOONZ_ENGINE_DATA_DIR) +
                           "/fx_frames." + platform() + ".txt";
  if (std::getenv("NEXTTOONZ_PINNED_WRITE")) {
    std::ofstream(path, std::ios::binary) << out;
    return;
  }
  std::ifstream in(path, std::ios::binary);
  if (!in.good())
    GTEST_SKIP() << "no pinned file for this platform yet: " << path;
  std::stringstream pinned;
  pinned << in.rdbuf();
  EXPECT_EQ(out, pinned.str());
}

#ifndef NEXTTOONZ_WITH_QT
// The shader fxs on the CPU against the golden frames, Mesa's OpenGL: the
// same pictures. Nearly so for fx_sweep_gpu_a, the generators, whose noise is
// the last bits of a sine: 6% of the caustics' pixels on the iMac.
TEST(FxFrames, TheShaderFxsOnTheCpuAreTheGoldenOnes) {
  Golden goldens[] = {{"shader_fx", 0.001},
                      {"fx_sweep_gpuin_a", 0.001},
                      {"fx_sweep_gpu_a", 0.15}};
  for (Golden &golden : goldens) {
    SCOPED_TRACE(golden.scene);
    nt::Status status;
    std::unique_ptr<nt::Scene> scene(engine()->openScene(
        (project() + "/scenes/" + golden.scene + ".tnz").c_str(), &status));
    ASSERT_TRUE(scene) << status.message();
    std::unique_ptr<nt::RenderJob> job(scene->newRenderJob(nullptr, &status));
    ASSERT_TRUE(job) << status.message();
    job->setOutput(nt::Output::buffers);
    job->setThreadCount(nt::threadsSingle);
    job->setFrameCallback(&compareWithGolden, &golden);
    status = job->run();
    EXPECT_TRUE(status.ok()) << status.message();
    EXPECT_GT(golden.compared, 0);
  }
}
#endif
