// The scenes with GPU fxs (the shader fxs, the flow paint brush), loaded and
// saved again with the real fxs (tnzstdfxgl, step 19e of
// doc/nexttoonz_core_noqt.md): what is written is pinned
// (data/resave_gpu/). tests/unit/fx/test_fx_placeholders.cpp does the same where
// those fxs are placeholders and compares with the same files: a
// placeholder writes back what the real fx would.
//
// Saving a scene twice does not give the same bytes, not even with the same
// program (pointer-ordered sets, scene_canonical.h): each scene is pinned in
// its canonical form, every token of every object in its order but for
// those sets. That a placeholder's parameters come back byte for byte is
// tested on the streams themselves (tests/unit/tnzcore/test_tstream_raw.cpp).

#include <gtest/gtest.h>

#include "toonzlib_test_env.h"
#include "scene_canonical.h"

#include "tconvert.h"
#include "tfilepath.h"
#include "toonz/imagestyles.h"
#include "toonz/toonzscene.h"
#include "toonz/txsheet.h"

#include <fstream>
#include <iterator>
#include <memory>
#include <string>

namespace {

const char* const kGpuScenes[] = {"shader_fx", "fx_sweep_gpu_a",
                                  "fx_sweep_gpuin_a", "fx_sweep_iwa_a"};

}  // namespace

TEST(GpuFxResave, TheBytesArePinned) {
  for (const char* name : kGpuScenes) {
    SCOPED_TRACE(name);
    const TFilePath project =
        nexttoonz_test::copyFixtureProject(std::string("resave_") + name);
    const TFilePath resaved =
        project + "scenes" + (std::string(name) + "_resaved.tnz");
    ToonzScene scene;
    TImageStyle::setCurrentScene(&scene);
    scene.load(project + "scenes" + (std::string(name) + ".tnz"));
    TImageStyle::setCurrentScene(nullptr);
    ASSERT_GT(scene.getXsheet()->getColumnCount(), 0);
    scene.save(resaved, nullptr, /*saveSceneIcon=*/false);

    std::ifstream in(::to_string(resaved.getWideString()), std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(in)),
                      std::istreambuf_iterator<char>());
    ASSERT_FALSE(bytes.empty());
    nexttoonz_test::expectPinnedText("resave_gpu", name,
                                     nexttoonz_test::canonicalScene(bytes));
  }
}
