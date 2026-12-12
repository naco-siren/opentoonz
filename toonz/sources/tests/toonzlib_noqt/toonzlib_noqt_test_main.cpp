// main() and the global environment of nexttoonz_toonzlib_noqt_tests: the
// toonzlib tests that run in the build without Qt (step 18d of
// doc/nexttoonz_core_noqt.md), where toonzlib links since then. The same
// set-up as ../toonzlib/toonzlib_test_main.cpp, without Qt: a scratch copy
// of stuff/ as TOONZROOT, the standard image readers and writers, colorfx;
// no OpenGL (not in that build). And of nexttoonz_fx_noqt_tests
// (../fx_noqt, step 19g; NEXTTOONZ_FX_TESTS), with stdfx and the
// placeholders of the fxs that build does not have.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "colorfx.h"
#include "tenv.h"
#include "tfilepath.h"
#include "tiio_std.h"
#include "tnzimage.h"
#include "tpalette.h"
#include "tsimplecolorstyles.h"
#include "tsystem.h"
#include "tvectorbrushstyle.h"
#include "toonz/imagestyles.h"
#include "toonz/preferences.h"
#include "toonz/tproject.h"
#ifdef NEXTTOONZ_FX_TESTS
#include "stdfx/fxplaceholder.h"
#include "tthread.h"

DV_IMPORT_API void initStdFx();
#endif

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace {

fs::path g_scratchRoot;
std::string g_argv0;

TFilePath toTFilePath(const fs::path &p) { return TFilePath(p.wstring()); }

// stuff/ minus doc/ and library/ but library/shaders/, as the toonzlib tests
void copyStuff(const fs::path &dst, const fs::path &src) {
  fs::create_directories(dst);
  for (const auto &entry : fs::directory_iterator(src)) {
    const std::string name = entry.path().filename().string();
    if (name == "doc" || name == "library") continue;
    fs::copy(entry.path(), dst / name,
             fs::copy_options::recursive | fs::copy_options::copy_symlinks);
  }
  fs::create_directories(dst / "library");
  fs::copy(src / "library" / "shaders", dst / "library" / "shaders",
           fs::copy_options::recursive);
}

class ToonzlibEnvironment final : public ::testing::Environment {
public:
  void SetUp() override {
    const fs::path stuffSource(NEXTTOONZ_STUFF_DIR);
    ASSERT_TRUE(fs::exists(stuffSource))
        << "stuff dir not found: " << NEXTTOONZ_STUFF_DIR;
    ASSERT_TRUE(TFileStatus(nexttoonz_test::fixtureProjectFile()).doesExist())
        << "reference project not found: " << NEXTTOONZ_FIXTURE_DIR;

    const fs::path stuff = g_scratchRoot / "stuff";
    copyStuff(stuff, stuffSource);

    TEnv::setRootVarName("TOONZROOT");
    TEnv::setSystemVarPrefix("TOONZ");
    TEnv::setApplicationFileName(g_argv0.c_str());
    TEnv::setStuffDir(toTFilePath(stuff));

    Tiio::defineStd();
    initImageIo();
#ifdef NEXTTOONZ_FX_TESTS
    initStdFx();
    FxPlaceholders::install();
#endif
    initColorFx();
    Preferences::instance();
#ifdef NEXTTOONZ_FX_TESTS
    TThread::init();  // they render
#endif
    const TFilePath library = toTFilePath(stuffSource / "library");
    TRasterImagePatternStrokeStyle::setRootDir(library);
    TVectorImagePatternStrokeStyle::setRootDir(library);
    TVectorBrushStyle::setRootDir(library);
    TPalette::setRootDir(library);
    TImageStyle::setLibraryDir(library);

    TProjectManager *pm = TProjectManager::instance();
    pm->addProjectsRoot(nexttoonz_test::fixtureProjectDir().getParentDir());
    pm->setCurrentProjectPath(nexttoonz_test::fixtureProjectFile());
  }
};

}  // namespace

namespace nexttoonz_test {

TFilePath fixtureProjectDir() {
  return toTFilePath(fs::path(NEXTTOONZ_FIXTURE_DIR).lexically_normal());
}

TFilePath fixturePath(const std::string &relativePath) {
  return fixtureProjectDir() + TFilePath(relativePath);
}

TFilePath fixtureProjectFile() {
  return fixtureProjectDir() + "reference_project_otprj.xml";
}

TFilePath makeScratchDir(const std::string &name) {
  const fs::path dir = g_scratchRoot / "work" / name;
  fs::remove_all(dir);
  fs::create_directories(dir);
  return toTFilePath(dir);
}

TFilePath copyFixtureProject(const std::string &scratchName) {
  TFilePath project = makeScratchDir(scratchName) + "reference_project";
  TSystem::copyDir(project, fixtureProjectDir());
  return project;
}

void expectPinnedText(const std::string &dir, const std::string &name,
                      const std::string &text) {
  const fs::path folder = fs::path(NEXTTOONZ_TOONZLIB_DATA_DIR) / dir;
  const fs::path path   = folder / (name + ".txt");
  if (std::getenv("NEXTTOONZ_PINNED_WRITE")) {
    fs::create_directories(folder);
    std::ofstream f(path, std::ios::binary);
    ASSERT_TRUE(f.good()) << path.string();
    f << text;
    return;
  }
  std::ifstream f(path, std::ios::binary);
  ASSERT_TRUE(f.good()) << path.string();
  std::stringstream pinned;
  pinned << f.rdbuf();
  EXPECT_EQ(text, pinned.str()) << dir << "/" << name;
}

}  // namespace nexttoonz_test

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  if (::testing::GTEST_FLAG(list_tests)) return RUN_ALL_TESTS();

  g_argv0       = argv[0];
  g_scratchRoot = fs::temp_directory_path() /
                  ("nexttoonz_toonzlib_noqt_tests-" + std::to_string(getpid()));
  fs::remove_all(g_scratchRoot);
  fs::create_directories(g_scratchRoot);

  ::testing::AddGlobalTestEnvironment(new ToonzlibEnvironment);
  const int result = RUN_ALL_TESTS();

  std::error_code ec;
  fs::remove_all(g_scratchRoot, ec);
  return result;
}
