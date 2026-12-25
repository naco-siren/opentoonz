// An engine for scenes (EngineUse::scenes, step 11.2b of
// doc/nexttoonz_core_noqt.md, decision Q11.2-B): tcleanup's setup, with no
// Qt application object, no render. Only in nexttoonz_engine_scenes_tests.

#include "engine_test_env.h"

#include "engine/ntrenderjob.h"

#include <gtest/gtest.h>

#ifdef NEXTTOONZ_WITH_QT
#include <QCoreApplication>
#endif

#include <memory>
#include <string>

using engine_test::engine;
using engine_test::project;

TEST(ScenesEngine, MakesNoApplicationObject) {
  EXPECT_EQ(engine()->use(), nt::EngineUse::scenes);
#ifdef NEXTTOONZ_WITH_QT
  EXPECT_EQ(QCoreApplication::instance(), nullptr);
#endif
  EXPECT_STRNE(engine()->stuffDir(), "");
}

TEST(ScenesEngine, OpensScenesInTheirProjectsButDoesNotRender) {
  nt::Status status;
  std::unique_ptr<nt::Scene> scene(engine()->openScene(
      (project() + "/scenes/raster_png_basic.tnz").c_str(), &status));
  ASSERT_TRUE(scene) << status.message();
  EXPECT_STREQ(scene->projectName(), "reference_project");
  EXPECT_GT(scene->frameCount(), 0);
  EXPECT_EQ(scene->newRenderJob(nullptr, &status), nullptr);
  EXPECT_EQ(status.code(), nt::Code::invalidArgument);
}

// The stdfx library is loaded with the engine and registers its fxs, so a
// scene with fxs reads (tcleanup could not read them: "can't read").
TEST(ScenesEngine, ReadsScenesWithFxs) {
  nt::Status status;
  std::unique_ptr<nt::Scene> scene(engine()->openScene(
      (project() + "/scenes/fx_blur_over_colorcard.tnz").c_str(), &status,
      nt::SceneOpen::noResources));
  EXPECT_TRUE(scene) << status.message();
}
