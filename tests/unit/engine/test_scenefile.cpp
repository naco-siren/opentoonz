// Engine::openScene(..., SceneOpen::fileOnly) (step 11.1b of
// doc/nexttoonz_core_noqt.md, decision Q11.1-B): the scene file alone, as
// tconverter's -s read it, for its settings. In both test programs.

#include "engine_test_env.h"

#include "engine/ntrenderjob.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

namespace fs = std::filesystem;
using engine_test::engine;
using engine_test::project;
using engine_test::scratch;

namespace {

std::unique_ptr<nt::Scene> openFile(const std::string &path,
                                    nt::Status *status = nullptr) {
  return std::unique_ptr<nt::Scene>(engine()->openScene(
      path.c_str(), status, nt::SceneOpen::fileOnly));
}

}  // namespace

TEST(SceneFile, GivesTheSettingsWithoutAProject) {
  nt::Status status;
  auto scene = openFile(project() + "/scenes/raster_png_basic.tnz", &status);
  ASSERT_TRUE(scene) << status.message();
  EXPECT_STREQ(scene->name(), "raster_png_basic");
  EXPECT_STREQ(scene->projectName(), "");
  EXPECT_GT(scene->frameCount(), 0);
  EXPECT_GT(scene->camera().xRes, 0);
  nt::OutputInfo output = scene->output();
  EXPECT_STREQ(output.path, "");
  EXPECT_GE(output.to, output.from);

  // for its settings only
  EXPECT_EQ(scene->newRenderJob(nullptr, &status), nullptr);
  EXPECT_EQ(status.code(), nt::Code::invalidArgument);
}

TEST(SceneFile, OutsideAnyProject) {
  fs::path dir = fs::path(scratch()) / "no_project";
  fs::create_directories(dir);
  fs::copy_file(project() + "/scenes/raster_png_basic.tnz",
                dir / "loose.tnz", fs::copy_options::overwrite_existing);
  nt::Status status;
  auto scene = openFile((dir / "loose.tnz").string(), &status);
  ASSERT_TRUE(scene) << status.message();
  EXPECT_STREQ(scene->name(), "loose");
}

TEST(SceneFile, MissingIsBadInput) {
  nt::Status status;
  EXPECT_FALSE(openFile(project() + "/scenes/nope.tnz", &status));
  EXPECT_EQ(status.code(), nt::Code::badInput);
}

// as tconverter: what does not read gives a warning, and the scene as it
// loaded (here, nothing of it)
TEST(SceneFile, UnreadableGivesAWarningAndTheScene) {
  fs::path bad = fs::path(scratch()) / "bad.tnz";
  std::ofstream(bad) << "not a scene\n";
  size_t before = engine_test::log().size();
  nt::Status status;
  auto scene = openFile(bad.string(), &status);
  ASSERT_TRUE(scene) << status.message();
  EXPECT_TRUE(status.ok());
  ASSERT_EQ(engine_test::log().size(), before + 1);
  EXPECT_EQ(engine_test::log().back().rfind("1 There were problems loading "
                                            "the scene ",
                                            0),
            0u)
      << engine_test::log().back();
}
