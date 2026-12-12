// An engine for levels only (EngineUse::levels, step 11.1b of
// doc/nexttoonz_core_noqt.md, decision Q11.1-A): tconverter's setup, with
// no Qt application object and no render. Only in
// nexttoonz_engine_levels_tests.

#include "engine_test_env.h"

#include "engine/ntcleanupjob.h"

#include <gtest/gtest.h>

#ifdef NEXTTOONZ_WITH_QT
#include <QCoreApplication>
#endif

#include <memory>
#include <string>

using engine_test::engine;
using engine_test::project;

TEST(LevelsEngine, MakesNoApplicationObject) {
  EXPECT_EQ(engine()->use(), nt::EngineUse::levels);
#ifdef NEXTTOONZ_WITH_QT
  EXPECT_EQ(QCoreApplication::instance(), nullptr);
#endif
  EXPECT_STRNE(engine()->stuffDir(), "");
}

TEST(LevelsEngine, OpensScenesAsFilesOnly) {
  nt::Status status;
  std::unique_ptr<nt::Scene> scene(engine()->openScene(
      (project() + "/scenes/raster_png_basic.tnz").c_str(), &status));
  EXPECT_FALSE(scene);
  EXPECT_EQ(status.code(), nt::Code::invalidArgument);
}

TEST(LevelsEngine, DoesNotCleanUp) {
  nt::Status status;
  EXPECT_EQ(engine()->newCleanupJob((project() + "/scenes/x.cln").c_str(), &status),
            nullptr);
  EXPECT_EQ(status.code(), nt::Code::invalidArgument);
}
