// nt::Status, nt::Engine and nt::Scene (step 11b of
// doc/nexttoonz_core_noqt.md): the engine opens the reference project's
// scenes and reads what tcomposer reads from them; the errors come back as
// statuses with the codes of the command line.

#include "engine_test_env.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

namespace fs = std::filesystem;
using engine_test::engine;
using engine_test::project;

namespace {

std::unique_ptr<nt::Scene> open(const std::string &path,
                                nt::Status *status = nullptr) {
  return std::unique_ptr<nt::Scene>(
      engine()->openScene(path.c_str(), status));
}

std::string scene(const std::string &name) {
  return project() + "/scenes/" + name + ".tnz";
}

bool endsWith(const std::string &s, const std::string &end) {
  return s.size() >= end.size() &&
         s.compare(s.size() - end.size(), end.size(), end) == 0;
}

}  // namespace

TEST(Status, OkByDefaultCopiesItsMessage) {
  nt::Status ok;
  EXPECT_TRUE(ok.ok());
  EXPECT_STREQ(ok.message(), "");

  nt::Status bad(nt::Code::badInput, "no such file");
  EXPECT_FALSE(bad.ok());
  EXPECT_EQ(bad.code(), nt::Code::badInput);
  nt::Status copy(bad);
  ok = bad;
  bad = nt::Status();
  EXPECT_STREQ(copy.message(), "no such file");
  EXPECT_STREQ(ok.message(), "no such file");
  EXPECT_STREQ(bad.message(), "");
  ok = ok;  // self-assignment
  EXPECT_STREQ(ok.message(), "no such file");
}

TEST(Engine, OnlyOnePerProcess) {
  nt::Status status;
  EXPECT_EQ(nt::Engine::create(nt::EngineConfig(), &status), nullptr);
  EXPECT_EQ(status.code(), nt::Code::invalidArgument);
}

TEST(Engine, UsesTheGivenStuffDirectory) {
  EXPECT_EQ(fs::canonical(engine()->stuffDir()),
            fs::canonical(engine_test::scratch() + "/stuff"));
}

TEST(Scene, ReadsWhatTcomposerReads) {
  engine_test::log().clear();
  nt::Status status;
  auto s = open(scene("raster_png_basic"), &status);
  ASSERT_TRUE(s) << status.message();
  EXPECT_TRUE(status.ok());
  EXPECT_STREQ(s->name(), "raster_png_basic");
  EXPECT_STREQ(s->projectName(), "reference_project");
  EXPECT_EQ(s->frameCount(), 8);

  nt::CameraInfo camera = s->camera();
  EXPECT_EQ(camera.xRes, 320);
  EXPECT_EQ(camera.yRes, 180);
  EXPECT_GT(camera.width, 0);
  EXPECT_GT(camera.xDpi, 0);

  nt::OutputInfo out = s->output();
  EXPECT_EQ(out.from, 1);
  EXPECT_EQ(out.to, 8);
  EXPECT_EQ(out.step, 1);
  EXPECT_EQ(out.shrink, 1);
  EXPECT_EQ(out.bpp, 32);
  EXPECT_EQ(out.frameRate, 24);
  EXPECT_EQ(out.multimedia, 0);
  EXPECT_EQ(out.threadIndex, 2);
  EXPECT_EQ(out.maxTileSizeIndex, 0);
  ASSERT_NE(out.path, nullptr);
  // tcomposer's "Generating ..." without -o (tests/cli)
  EXPECT_EQ(fs::path(out.path), fs::path(project()) / "outputs" /
                                    "raster_png_basic.png");

  // what tcomposer printed, in its order
  std::vector<std::string> expected = {"0 Loading raster_png_basic",
                                       "0 project: reference_project",
                                       "0 scene loaded"};
  EXPECT_EQ(engine_test::log(), expected);
}

// Every reference scene opens, and its output range has as many frames as
// tcomposer renders for it: the golden tests' frames.
TEST(Scene, EveryReferenceSceneOpensWithItsGoldenFrameCount) {
  int scenes = 0, compared = 0;
  for (const auto &entry : fs::directory_iterator(project() + "/scenes")) {
    if (entry.path().extension() != ".tnz") continue;
    std::string name = entry.path().stem().string();
    SCOPED_TRACE(name);
    nt::Status status;
    auto s = open(entry.path().string(), &status);
    ASSERT_TRUE(s) << status.message();
    ++scenes;
    fs::path golden = fs::path(NEXTTOONZ_GOLDEN_DIR) / name;
    if (!fs::is_directory(golden)) continue;
    int goldenFrames = 0;
    for (const auto &f : fs::directory_iterator(golden))
      if (f.path().extension() == ".png") ++goldenFrames;
    nt::OutputInfo out = s->output();
    int frames = (out.to - out.from) / out.step + 1;
    EXPECT_EQ(frames, goldenFrames);
    ++compared;
  }
  EXPECT_GE(scenes, 35);
  EXPECT_GE(compared, 35);  // every scene has goldens (some Linux-only)
}

TEST(Scene, AMissingSceneIsBadInput) {
  nt::Status status;
  EXPECT_FALSE(open(scene("no_such_scene"), &status));
  EXPECT_EQ(status.code(), nt::Code::badInput);
  EXPECT_NE(std::strstr(status.message(), "scene not found"), nullptr)
      << status.message();
}

TEST(Scene, ASceneInNoProjectIsBadInput) {
  fs::path loose = fs::path(engine_test::scratch()) / "loose";
  fs::create_directories(loose);
  fs::copy_file(scene("raster_png_basic"), loose / "x.tnz",
                fs::copy_options::overwrite_existing);
  nt::Status status;
  EXPECT_FALSE(open((loose / "x.tnz").string(), &status));
  EXPECT_EQ(status.code(), nt::Code::badInput);
  EXPECT_STREQ(status.message(), "Couldn't find the project");
}

TEST(Scene, AFileThatIsNoSceneIsBadInput) {
  std::string path = scene("not_a_scene");
  std::ofstream(path) << "this is not a scene";
  nt::Status status;
  std::unique_ptr<nt::Scene> s = open(path, &status);
  fs::remove(path);
  EXPECT_FALSE(s);
  EXPECT_EQ(status.code(), nt::Code::badInput) << status.message();
}

TEST(Scene, NoPathIsInvalidArgument) {
  nt::Status status;
  EXPECT_EQ(engine()->openScene(nullptr, &status), nullptr);
  EXPECT_EQ(status.code(), nt::Code::invalidArgument);
  EXPECT_EQ(engine()->openScene("", nullptr), nullptr);  // status may be null
}

TEST(Scene, SeveralAtOnce) {
  auto a = open(scene("vector_basic"));
  auto b = open(scene("toonz_raster_basic"));
  ASSERT_TRUE(a);
  ASSERT_TRUE(b);
  EXPECT_STREQ(a->name(), "vector_basic");
  EXPECT_STREQ(b->name(), "toonz_raster_basic");
  a.reset();
  EXPECT_GT(b->frameCount(), 0);
}
