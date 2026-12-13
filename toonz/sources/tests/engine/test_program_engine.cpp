// The engine of a program that has set the core up itself
// (EngineSetup::byProgram, step 20.1b of doc/nexttoonz_core_noqt.md, decision
// Q20.1-A): the application's case. This program's main() does what the
// application's does (program_setup.cpp), and it shows two things:
// - create() sets nothing up a second time (below);
// - nothing is missing: the other tests of this program (the renders of
//   test_fx_frames.cpp and test_application_render.cpp, the jobs, the scene
//   files) are those of nexttoonz_engine_tests, whose engine sets everything
//   up, with the same pinned files.
// That the image cache stays the program's is checked when the engine goes,
// at the end of main().

#include "engine_test_env.h"
#include "program_setup.h"

#include "engine/ntengine.h"

#include "tconvert.h"
#include "tenv.h"
#include "tfiletype.h"
#include "tunit.h"
#include "tvectorbrushstyle.h"

#include <gtest/gtest.h>

#include <string>

using engine_test::engine;
using engine_test::ProgramSetup;
using engine_test::programSetup;

namespace {

void expectMissing(const nt::Status &status, const std::string &what) {
  EXPECT_EQ(status.code(), nt::Code::environment);
  EXPECT_NE(std::string(status.message()).find(what), std::string::npos)
      << status.message();
}

}  // namespace

TEST(ProgramEngine, SaysWhatTheProgramHasNotSetUp) {
  const ProgramSetup &s = programSetup();
  expectMissing(s.beforeAnything, "the stuff directory");
  expectMissing(s.beforeThreads, "TThread::init()");
}

// It would neither call the hooks nor set the paths.
TEST(ProgramEngine, RefusesWhatItWouldNotUse) {
  const ProgramSetup &s = programSetup();
  EXPECT_EQ(s.withAHook.code(), nt::Code::invalidArgument);
  EXPECT_EQ(s.withPaths.code(), nt::Code::invalidArgument);
  EXPECT_EQ(s.forLevels.code(), nt::Code::invalidArgument);
}

TEST(ProgramEngine, SetsNothingUpAgain) {
  const ProgramSetup &s = programSetup();
  ASSERT_TRUE(engine());
  EXPECT_EQ(engine()->use(), nt::EngineUse::render);
  EXPECT_EQ(std::string(engine()->stuffDir()),
            ::to_string(TEnv::getStuffDir()));

  EXPECT_EQ(s.threadInits, 0);
  // addCameraMeasures() makes the measures anew, with the engine's camera
  EXPECT_EQ(TMeasureManager::instance()->get("zdepth"), s.zdepth);
  // the library folders
  EXPECT_EQ(TVectorBrushStyle::getRootDir(), s.brushes);
  // initImageIo() declares the formats' types
  EXPECT_EQ(TFileType::getInfoFromExtension(std::string("rgb")),
            TFileType::UNKNOW_FILE);
}

TEST(ProgramEngine, OncePerProcess) {
  nt::EngineConfig config;
  config.setup = nt::EngineSetup::byProgram;
  nt::Status status;
  EXPECT_EQ(nt::Engine::create(config, &status), nullptr);
  EXPECT_EQ(status.code(), nt::Code::invalidArgument);
}
