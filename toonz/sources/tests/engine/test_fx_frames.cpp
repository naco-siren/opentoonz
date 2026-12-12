// The scenes with effects that the iPad demo shell renders in its "Fx"
// segment (ios_demo, step 19h of doc/nexttoonz_core_noqt.md), rendered the
// same way: the engine API, pixel buffers, one thread. The frames' hashes
// are pinned (data/fx_frames.<platform>.txt) and the same with Qt and
// without, but for the fxs the build without Qt does not have (the shader
// fxs, the flow paint brush, the bloom: placeholders there), which are
// neither pinned nor compared.
//
// With NEXTTOONZ_FX_DUMP=<folder> every frame, those too, is written there
// as <scene>_<frame>.rgba, for tools/ios/compare_fx.sh.

#include "engine_test_env.h"

#include "engine/ntpixelbuffer.h"
#include "engine/ntrenderjob.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>

using engine_test::engine;
using engine_test::project;

namespace {

struct FxScene {
  const char *name;
  std::set<int> desktopOnly;  // frames with a GPU or OpenCV fx
};
// the shell's, in its order (ios_demo/main.mm)
const FxScene kScenes[] = {
    {"fx_blur_over_colorcard", {}},
    {"particles_basic", {}},
    {"fx_sweep_iwa_a", {3, 11}},  // the bloom, the flow paint brush
    {"shader_fx", {1, 2, 3, 4, 5, 6, 7, 8}},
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
    status = job->run();
    EXPECT_TRUE(status.ok()) << status.message();
    EXPECT_FALSE(kept.hashes.empty());
    for (const auto &h : kept.hashes)
      if (!fx.desktopOnly.count(h.first))
        out += std::string(fx.name) + " " + std::to_string(h.first) + " " +
               h.second + "\n";
  }

  const std::string path =
      std::string(NEXTTOONZ_ENGINE_DATA_DIR) + "/fx_frames." + platform() +
      ".txt";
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
