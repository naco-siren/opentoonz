// The engine API's tests (step 11b of doc/nexttoonz_core_noqt.md). A program
// of its own: the engine is created once per process. With Qt, main() makes
// the application object rendering needs, as tcomposer (step 20f). Each
// process gets scratch copies of stuff/ and of the reference project,
// removed when it ends.
//
// Built four times: nexttoonz_engine_tests with an engine for rendering;
// with NEXTTOONZ_ENGINE_LEVELS, nexttoonz_engine_levels_tests with one for
// levels only (EngineUse::levels, step 11.1b); with NEXTTOONZ_ENGINE_SCENES,
// nexttoonz_engine_scenes_tests with one for scenes (EngineUse::scenes, step
// 11.2b); these two make no application object. And with
// NEXTTOONZ_ENGINE_PROGRAM, nexttoonz_engine_program_tests with one for
// rendering over a core that main() sets up itself, as the application
// (EngineSetup::byProgram, step 20.1b; program_setup.cpp).
//
// With NEXTTOONZ_ENGINE_WITHOUT_APPLICATION set it makes none to render
// either, and checks that create() says so (a ctest of its own).

#include "engine_test_env.h"
#ifdef NEXTTOONZ_ENGINE_PROGRAM
#include "program_setup.h"
#endif

#ifdef NEXTTOONZ_WITH_QT
// the GPU fxs, which the engine does not link: installed as tcomposer does
// (step 19e of doc/nexttoonz_core_noqt.md)
#include "stdfx/shaderfx.h"
#include "tfilepath.h"
#include "tnzqt.h"
#include "toonz/toonzfolders.h"
#include "tsystem.h"

#include <QApplication>
#else
// as the iPad's shell (step 19h): placeholders for the fxs stdfx does not
// have, and its main thread dispatcher
#include "stdfx/fxplaceholder.h"
#include "stdfx/shaderprograms.h"
#include "tfilepath.h"
#include "toonz/toonzfolders.h"
#include "tgcddispatcher.h"
#endif

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace {

fs::path g_scratch;
nt::Engine *g_engine = nullptr;
std::vector<std::string> g_log;

void copyTree(const fs::path &from, const fs::path &to) {
  fs::create_directories(to);
  for (const auto &entry : fs::directory_iterator(from)) {
    if (entry.path().filename() == "doc") continue;
    fs::copy(entry.path(), to / entry.path().filename(),
             fs::copy_options::recursive | fs::copy_options::copy_symlinks);
  }
}

void record(void *, nt::LogLevel level, const char *message) {
  g_log.push_back(std::to_string(int(level)) + " " + message);
}

}  // namespace

namespace engine_test {

nt::Engine *engine() { return g_engine; }
std::string scratch() { return g_scratch.string(); }
std::string project() { return (g_scratch / "reference_project").string(); }
std::vector<std::string> &log() { return g_log; }

}  // namespace engine_test

int main(int argc, char **argv) {
#ifdef NEXTTOONZ_WITH_QT
  TnzQt::installServices();  // as every desktop program
#endif
  ::testing::InitGoogleTest(&argc, argv);
  // ctest lists the tests at build time: no engine for that
  if (::testing::GTEST_FLAG(list_tests)) return RUN_ALL_TESTS();
#ifdef __linux__
  // headless, as the golden tests
  setenv("QT_QPA_PLATFORM", "offscreen", 0);
#endif

#if defined(NEXTTOONZ_ENGINE_LEVELS)
  const char *name = "nexttoonz_engine_levels_tests_";
#elif defined(NEXTTOONZ_ENGINE_SCENES)
  const char *name = "nexttoonz_engine_scenes_tests_";
#elif defined(NEXTTOONZ_ENGINE_PROGRAM)
  const char *name = "nexttoonz_engine_program_tests_";
#else
  const char *name = "nexttoonz_engine_tests_";
#endif
  g_scratch = fs::temp_directory_path() / (name + std::to_string(getpid()));
  fs::remove_all(g_scratch);
  copyTree(NEXTTOONZ_STUFF_DIR, g_scratch / "stuff");
  fs::create_directories(g_scratch / "stuff" / "projects");
  copyTree(NEXTTOONZ_FIXTURE_DIR, g_scratch / "reference_project");

#if defined(NEXTTOONZ_WITH_QT) && !defined(NEXTTOONZ_ENGINE_LEVELS) && \
    !defined(NEXTTOONZ_ENGINE_SCENES)
  const bool withoutApplication =
      getenv("NEXTTOONZ_ENGINE_WITHOUT_APPLICATION") != nullptr;
  if (!withoutApplication) {
    TnzQt::disableWindowStateRestoration();
    new QApplication(argc, argv);  // lives as long as the process
    TnzQt::nameApplication();
  }
#else
  const bool withoutApplication = false;
#endif

  std::string stuff = (g_scratch / "stuff").string();
  nt::Status status;
#ifdef NEXTTOONZ_ENGINE_PROGRAM
  g_engine =
      engine_test::setUpAsTheApplication(argv[0], stuff, record, &status);
#else
  const char* systemPaths[] = {"TOONZROOT", stuff.c_str(), nullptr};
  nt::EngineConfig config;
  config.programPath = argv[0];
#ifdef NEXTTOONZ_WITH_QT
  initStdFxGl();
  config.installFxs = [](void*) {
    installShaderFxs(ToonzFolder::getLibraryFolder() + TFilePath("shaders"));
  };
#else
#ifdef __APPLE__
  TThread::setMainThreadDispatcher(TThread::gcdMainThreadDispatcher());
#endif
  config.installFxs = [](void *) {
    FxPlaceholders::install();
    // the shader fxs on the CPU
    loadShaderInterfaces(ToonzFolder::getLibraryFolder() +
                         TFilePath("shaders"));
  };
#endif
  config.systemPaths = systemPaths;
  config.log         = record;
#if defined(NEXTTOONZ_ENGINE_LEVELS)
  config.use = nt::EngineUse::levels;
#elif defined(NEXTTOONZ_ENGINE_SCENES)
  config.use = nt::EngineUse::scenes;
#endif
  g_engine = nt::Engine::create(config, &status);
#endif
  if (withoutApplication) {
    const bool told =
        !g_engine && status.code() == nt::Code::environment &&
        std::string(status.message()).find("QGuiApplication") !=
            std::string::npos;
    fprintf(stderr, "without an application object: %s\n", status.message());
    fs::remove_all(g_scratch);
    return told ? 0 : 1;
  }
  if (!g_engine) {
    fprintf(stderr, "engine_test_main: no engine: %s\n", status.message());
    return 1;
  }

  int result = RUN_ALL_TESTS();
#ifdef NEXTTOONZ_ENGINE_PROGRAM
  if (!engine_test::deleteTheProgramsEngine(g_engine)) result = 1;
#else
  delete g_engine;
#endif
  std::error_code ec;
  fs::remove_all(g_scratch, ec);
  return result;
}
