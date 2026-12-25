// Where TEnv looks on Apple's platforms (decision Q18-I of
// doc/nexttoonz_core_noqt.md): step 18e gives TEnv an iOS branch, which must
// not change a desktop path. On macOS the lookups of before are pinned: the
// application's name taken from its path, and the SystemVar.ini file asked
// for. On iOS (the simulator) the branch's own. The file is seen through
// the key-value store's factory.

#include <gtest/gtest.h>

#include "tenv.h"
#include "tfilepath.h"
#include "tkeyvaluestore.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#if defined(MACOSX)

namespace fs = std::filesystem;

namespace {

std::vector<std::wstring> g_opened;
TKeyValueStore::Factory g_builtIn = nullptr;

// records the file, then opens it as the built-in factory does
std::unique_ptr<TKeyValueStore> recordingFactory(const TFilePath &path) {
  g_opened.push_back(path.getWideString());
  return g_builtIn(path);
}

// A path setApplicationFileName() takes to the name: the bundle's
// executable (the name itself would not do: it is a path too)
std::string bundlePathOf(const std::string &name) {
#if TARGET_OS_IPHONE
  if (name.empty()) return "";
  return "/" + name + ".app/" + name;
#else
  if (name.empty()) return "x";
  return "/" + name + ".app/Contents/MacOS/" + name;
#endif
}

// The application name, the variable prefix, the folder and the store's
// factory, put back afterwards (the iPad simulator runs every test in one
// process).
struct Saved {
  std::string appFileName = TEnv::getApplicationFileName();
  std::string prefix      = TEnv::getSystemVarPrefix();
  fs::path cwd            = fs::current_path();
  TKeyValueStore::Factory factory = nullptr;
  ~Saved() {
    if (factory) TKeyValueStore::setFactory(factory);
    fs::current_path(cwd);
    TEnv::setSystemVarPrefix(prefix);
    TEnv::setApplicationFileName(bundlePathOf(appFileName));
  }
};

// The SystemVar.ini TEnv asks the store for, in folder `dir`
std::wstring systemVarFileAskedFor(const fs::path &dir) {
  Saved saved;
  fs::current_path(dir);
  TEnv::setSystemVarPrefix("NTPINTEST");
  g_opened.clear();
  saved.factory = TKeyValueStore::setFactory(&recordingFactory);
  g_builtIn     = saved.factory;
  TEnv::getSystemVarPathValue("NTPINTESTROOT");
  return g_opened.empty() ? L"" : g_opened.back();
}

}  // namespace

#if !TARGET_OS_IPHONE

// macOS: the name is the bundle's, three folders up from its executable
// (and for any other path too: find(".app") is taken as true unless the
// name starts with it).
TEST(TEnvPaths, MacOSApplicationNamesAsBefore) {
  Saved saved;
  const std::vector<std::pair<std::string, std::string>> cases = {
      {"/Applications/OpenToonz.app/Contents/MacOS/OpenToonz", "OpenToonz"},
      {"/a/b/c/tcomposer", "a"},
      {"/opt/x/OpenToonz.app/Contents/MacOS/tcomposer", "OpenToonz"},
      {"OpenToonz", ""},
  };
  for (const auto &c : cases) {
    TEnv::setApplicationFileName(c.first);
    EXPECT_EQ(c.second, TEnv::getApplicationFileName()) << c.first;
  }
}

// macOS: <name>.app/Contents/Resources/SystemVar.ini relative to the current
// folder, whether it is there or not (the one beside the executable is not)
TEST(TEnvPaths, MacOSSystemVarFileAsBefore) {
  const fs::path dir = fs::temp_directory_path() / "nexttoonz_tenv_paths";
  fs::remove_all(dir);
  fs::create_directories(dir);
  {
    Saved saved;
    TEnv::setApplicationFileName("/x/PinApp.app/Contents/MacOS/PinApp");
    EXPECT_EQ(L"PinApp.app/Contents/Resources/SystemVar.ini",
              systemVarFileAskedFor(dir));
    fs::create_directories(dir / "PinApp.app/Contents/Resources");
    std::ofstream(dir / "PinApp.app/Contents/Resources/SystemVar.ini")
        << "[General]\n";
    EXPECT_EQ(L"PinApp.app/Contents/Resources/SystemVar.ini",
              systemVarFileAskedFor(dir));
  }
  fs::remove_all(dir);
}

// Known issue 31: the current folder was taken as Latin-1, so portablestuff
// in a folder with other characters in its name ('?' in their place) or
// with Latin-1 ones (not UTF-8 then) was not found.
TEST(TEnvPaths, PortableStuffInAFolderOfAnyName) {
  const fs::path base = fs::temp_directory_path() / "nexttoonz_tenv_portable";
  fs::remove_all(base);
  for (const char *name :
       {"plain", "caf\xC3\xA9", "\xE6\x97\xA5\xE6\x9C\xAC"}) {
    SCOPED_TRACE(name);
    const fs::path dir = base / fs::u8path(name);
    fs::create_directories(dir / "portablestuff");
    {
      Saved saved;
      fs::current_path(dir);
      TEnv::setApplicationFileName("/x/PinApp.app/Contents/MacOS/PinApp");
      EXPECT_TRUE(TEnv::getIsPortable());
      fs::current_path(base);
      TEnv::setApplicationFileName("/x/PinApp.app/Contents/MacOS/PinApp");
      EXPECT_FALSE(TEnv::getIsPortable());
    }
  }
  fs::remove_all(base);
}

#else

// iOS (step 18e): the name is the bundle's, one folder up from its
// executable (the bundle has no Contents/MacOS)
TEST(TEnvPaths, IOSApplicationNames) {
  Saved saved;
  TEnv::setApplicationFileName(
      "/private/var/containers/Bundle/Application/X/NextToonzDemo.app/"
      "NextToonzDemo");
  EXPECT_EQ("NextToonzDemo", TEnv::getApplicationFileName());
  TEnv::setApplicationFileName("/x/PinApp.app/PinApp");
  EXPECT_EQ("PinApp", TEnv::getApplicationFileName());
}

// iOS: <name>.app/SystemVar.ini relative to the current folder when it is
// there, otherwise SystemVar.ini in the bundle (the executable's folder)
TEST(TEnvPaths, IOSSystemVarFile) {
  const fs::path dir = fs::temp_directory_path() / "nexttoonz_tenv_paths";
  fs::remove_all(dir);
  fs::create_directories(dir / "PinApp.app");
  std::ofstream(dir / "PinApp.app/SystemVar.ini") << "[General]\n";
  {
    Saved saved;
    TEnv::setApplicationFileName("/x/PinApp.app/PinApp");
    EXPECT_EQ(L"PinApp.app/SystemVar.ini", systemVarFileAskedFor(dir));
    // not there: the bundle's
    TEnv::setApplicationFileName("/x/Other.app/Other");
    const std::wstring inBundle = systemVarFileAskedFor(dir);
    EXPECT_NE(L"Other.app/SystemVar.ini", inBundle);
    const std::wstring tail = L"/SystemVar.ini";
    ASSERT_GT(inBundle.size(), tail.size());
    EXPECT_EQ(tail, inBundle.substr(inBundle.size() - tail.size()));
  }
  fs::remove_all(dir);
}

#endif
#endif  // MACOSX
