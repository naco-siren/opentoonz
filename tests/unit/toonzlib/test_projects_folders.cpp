// The projects folders in Documents and on the Desktop since the rename to
// NextToonz (ToonzFolder::getProjectsFolders; decision of 2026-12-25,
// question 7): the application's own is made when it is not there and comes
// first; the official release's, OpenToonz, is listed when it is there, and
// is never made. Documents and the Desktop are folders of a scratch
// directory, given through the core's standard locations service.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tconvert.h"
#include "tenv.h"
#include "tfilepath.h"
#include "tsystem.h"
#include "toonz/preferences.h"
#include "toonz/toonzfolders.h"

#include <string>
#include <vector>

namespace {

TFilePath home;

std::vector<std::wstring> scratchLocations(TSystem::StandardLocation which,
                                           bool) {
  if (which == TSystem::StandardLocation::Documents)
    return {(home + "Documents").getWideString()};
  if (which == TSystem::StandardLocation::Desktop)
    return {(home + "Desktop").getWideString()};
  return {};
}

class ProjectsFolders : public ::testing::Test {
protected:
  void SetUp() override {
    home = nexttoonz_test::makeScratchDir("projects_folders");
    TSystem::mkDir(home + "Documents");
    TSystem::mkDir(home + "Desktop");
    m_previousService = TSystem::setStandardLocationsService(&scratchLocations);
    m_previousRoot    = Preferences::instance()->getProjectRoot();
    // Documents and Desktop, not the stuff folder's projects
    Preferences::instance()->setValue(projectRoot, 0x04 | 0x02, false);
  }
  void TearDown() override {
    Preferences::instance()->setValue(projectRoot, m_previousRoot, false);
    TSystem::setStandardLocationsService(m_previousService);
  }

  static std::vector<std::string> folders() {
    std::vector<std::string> found;
    for (const TFilePath &fp : ToonzFolder::getProjectsFolders())
      found.push_back(::to_string((fp - home).getWideString()));
    return found;
  }

  TSystem::StandardLocationsService m_previousService = nullptr;
  int m_previousRoot                                 = 0;
};

}  // namespace

TEST_F(ProjectsFolders, OwnFoldersAreMadeAndTheOfficialOnesAreNot) {
  ASSERT_EQ(TEnv::getApplicationName(), "NextToonz");
  EXPECT_EQ(folders(), (std::vector<std::string>{"Documents/NextToonz",
                                                 "Desktop/NextToonz"}));
  EXPECT_TRUE(TFileStatus(home + "Documents/NextToonz").isDirectory());
  EXPECT_TRUE(TFileStatus(home + "Desktop/NextToonz").isDirectory());
  EXPECT_FALSE(TFileStatus(home + "Documents/OpenToonz").doesExist());
  EXPECT_FALSE(TFileStatus(home + "Desktop/OpenToonz").doesExist());
}

TEST_F(ProjectsFolders, TheOfficialOnesAreListedAfterTheOwnWhenThere) {
  TSystem::mkDir(home + "Documents/OpenToonz");
  TSystem::mkDir(home + "Documents/OpenToonz/sandbox");
  EXPECT_EQ(folders(),
            (std::vector<std::string>{"Documents/NextToonz",
                                      "Documents/OpenToonz",
                                      "Desktop/NextToonz"}));
  EXPECT_EQ(ToonzFolder::getFirstProjectsFolder(),
            home + "Documents/NextToonz");
  // a file of that name is not a projects folder
  TSystem::touchFile(home + "Desktop/OpenToonz");
  EXPECT_EQ(folders().size(), 3u);
  // listing writes nothing into the official one
  TFilePathSet inside = TSystem::readDirectory(home + "Documents/OpenToonz",
                                               false, false, true);
  EXPECT_EQ(inside.size(), 1u);
}
