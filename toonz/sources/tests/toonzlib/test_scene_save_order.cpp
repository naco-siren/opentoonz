// Known issue 68: the same scene saved twice gives the same bytes. The
// levels of a folder of the cast, and the fx nodes of the fx dag, were
// written in the order of their addresses, and with the fx nodes the
// places the fxs are defined and their ids in the file: four saves of one
// scene could give four files. Here a scene is loaded four times, each kept
// alive (so that the objects are at other addresses), and each saved.

#include <gtest/gtest.h>

#include "toonzlib_test_env.h"

#include "tconvert.h"
#include "tfilepath.h"
#include "toonz/imagestyles.h"
#include "toonz/toonzscene.h"
#include "toonz/txsheet.h"

#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace {

std::string readAll(const TFilePath &fp) {
  std::ifstream in(::to_string(fp.getWideString()), std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
}

}  // namespace

TEST(SceneSaveOrder, TheSameSceneSavedAgainGivesTheSameBytes) {
  // many fxs; many levels
  for (const char *name : {"fx_sweep_iwa_a", "stage_showcase"}) {
    SCOPED_TRACE(name);
    const TFilePath project = nexttoonz_test::copyFixtureProject(
        std::string("save_order_") + name);
    std::vector<std::unique_ptr<ToonzScene>> scenes;
    std::vector<std::string> saved;
    for (int i = 0; i < 4; ++i) {
      scenes.emplace_back(new ToonzScene);
      ToonzScene &scene = *scenes.back();
      TImageStyle::setCurrentScene(&scene);
      scene.load(project + "scenes" + (std::string(name) + ".tnz"));
      TImageStyle::setCurrentScene(nullptr);
      ASSERT_GT(scene.getXsheet()->getColumnCount(), 0);
      const TFilePath out =
          project + "scenes" +
          (std::string(name) + "_" + std::to_string(i) + ".tnz");
      scene.save(out, nullptr, /*saveSceneIcon=*/false);
      saved.push_back(readAll(out));
      ASSERT_FALSE(saved.back().empty());
    }
    for (int i = 1; i < 4; ++i) EXPECT_TRUE(saved[i] == saved[0]) << i;
  }
}
