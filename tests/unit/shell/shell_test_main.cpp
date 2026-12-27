// main() of nexttoonz_shell_tests: the engine as a native shell makes it, over
// scratch copies of stuff/ and of the reference project.

#include "shell_test_env.h"

#include "engine/ntengine.h"
#include "engine/ntstatus.h"
#include "stdfx/fxplaceholder.h"
#ifdef __APPLE__
#include "tgcddispatcher.h"
#endif

#include <cstdio>
#include <filesystem>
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
}  // namespace

namespace shell_test {
nt::Engine *engine() { return g_engine; }
TFilePath scratch() { return TFilePath(g_scratch.wstring()); }
TFilePath project() { return scratch() + TFilePath("reference_project"); }
}  // namespace shell_test

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  // ctest lists the tests at build time: no engine for that
  if (::testing::GTEST_FLAG(list_tests)) return RUN_ALL_TESTS();

  g_scratch = fs::temp_directory_path() /
              ("nexttoonz_shell_tests_" + std::to_string(getpid()));
  fs::remove_all(g_scratch);
  fs::create_directories(g_scratch / "stuff" / "projects");
  for (const auto &entry : fs::directory_iterator(NEXTTOONZ_STUFF_DIR))
    if (entry.path().filename() != "doc" &&
        entry.path().filename() != "projects")
      fs::copy(entry.path(), g_scratch / "stuff" / entry.path().filename(),
               fs::copy_options::recursive | fs::copy_options::copy_symlinks);
  fs::copy(NEXTTOONZ_FIXTURE_DIR, g_scratch / "reference_project",
           fs::copy_options::recursive);

#ifdef __APPLE__
  TThread::setMainThreadDispatcher(TThread::gcdMainThreadDispatcher());
#endif
  const std::string stuff   = (g_scratch / "stuff").string();
  const char *systemPaths[] = {"TOONZROOT", stuff.c_str(), nullptr};
  nt::EngineConfig config;
  config.programPath = argv[0];
  config.systemPaths = systemPaths;
  config.installFxs  = [](void *) { FxPlaceholders::install(); };
  nt::Status status;
  g_engine = nt::Engine::create(config, &status);
  if (!g_engine) {
    fprintf(stderr, "no engine: %s\n", status.message());
    return 1;
  }
  const int result = RUN_ALL_TESTS();
  // the shell is still there, with its scene: as a program that quits, the
  // process ends without taking the engine down
  std::error_code ec;
  fs::remove_all(g_scratch, ec);
  fflush(nullptr);
  _Exit(result);
}
