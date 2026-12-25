

#include "toonz/toonzfolders.h"
#include "tsystem.h"
#include "tenv.h"
#include "tconvert.h"
#include "toonz/preferences.h"

using namespace TEnv;

//-------------------------------------------------------------------
namespace {
// (QStandardPaths until step 17e: the system's standard locations)
TFilePath firstLocation(TSystem::StandardLocation which) {
  std::vector<std::wstring> l = TSystem::standardLocations(which);
  return l.empty() ? TFilePath() : TFilePath(l.front());
}

TFilePath getMyDocumentsPath() {
  return firstLocation(TSystem::StandardLocation::Documents);
}

// Desktop Path
TFilePath getDesktopPath() {
  return firstLocation(TSystem::StandardLocation::Desktop);
}

// QDir(dir).mkpath("."): false when it cannot be made (or dir is empty)
bool makePath(const std::wstring &dir) {
  if (dir.empty()) return false;
  try {
    TSystem::mkDir(TFilePath(dir));
  } catch (...) {
    return false;
  }
  return TFileStatus(TFilePath(dir)).isDirectory();
}

// The projects folder of the application's name in base (Documents, Desktop),
// made when it is not there; then the one of the official release, OpenToonz,
// only when it is there, so the projects in it can be seen: listed, never
// made, copied or written to by this (decision of 2026-12-25, question 7).
// The first stays the one new projects go into.
void addProjectsFolders(TFilePathSet &fps, const TFilePath &base) {
  TFilePath own = base + TEnv::getApplicationName();
  fps.push_back(own);
  if (!TSystem::doesExistFileOrLevel(own)) TSystem::mkDir(own);
  TFilePath official = base + "OpenToonz";
  if (official != own && TFileStatus(official).isDirectory())
    fps.push_back(official);
}
}  // namespace
//-------------------------------------------------------------------

TFilePath ToonzFolder::getModulesDir() {
  return getProfileFolder() + "layouts";
}

TFilePathSet ToonzFolder::getProjectsFolders() {
  int location = Preferences::instance()->getProjectRoot();
  std::wstring path =
      Preferences::instance()->getStringValueW(customProjectRoot);
  TFilePathSet fps;
  int projectPaths = Preferences::instance()->getProjectRoot();
  bool stuff       = projectPaths & 0x08;
  bool documents   = projectPaths & 0x04;
  bool desktop     = projectPaths & 0x02;
  bool custom      = projectPaths & 0x01;

  // make sure at least something is there
  if (!desktop && !custom && !documents) stuff = 1;
  TFilePathSet tempFps =
      getSystemVarPathSetValue(getSystemVarPrefix() + "PROJECTS");
  if (stuff) {
    for (TFilePath tempPath : tempFps) {
      if (TSystem::doesExistFileOrLevel(TFilePath(tempPath))) {
        fps.push_back(TFilePath(tempPath));
      }
    }
    if (tempFps.size() == 0)
      fps.push_back(TEnv::getStuffDir() +
                    TEnv::getSystemPathMap().at("PROJECTS"));
  }
  if (documents) addProjectsFolders(fps, getMyDocumentsPath());
  if (desktop) addProjectsFolders(fps, getDesktopPath());
  if (custom) {
    // QString::split("**"), empty parts kept
    std::vector<std::wstring> paths;
    for (size_t from = 0;;) {
      size_t to = path.find(L"**", from);
      paths.push_back(path.substr(from, to == std::wstring::npos
                                            ? std::wstring::npos
                                            : to - from));
      if (to == std::wstring::npos) break;
      from = to + 2;
    }
    for (const std::wstring &tempPath : paths) {
      if (TSystem::doesExistFileOrLevel(TFilePath(tempPath))) {
        fps.push_back(TFilePath(tempPath));
      }
    }
  }
  return fps;
}

TFilePath ToonzFolder::getFirstProjectsFolder() {
  TFilePathSet fps = getProjectsFolders();
  if (fps.empty())
    return TFilePath();
  else
    return *fps.begin();
}

TFilePath ToonzFolder::getLibraryFolder() {
  TFilePath fp = getSystemVarPathValue(getSystemVarPrefix() + "LIBRARY");
  if (fp == TFilePath())
    fp = getStuffDir() + TEnv::getSystemPathMap().at("LIBRARY");
  return fp;
}

TFilePath ToonzFolder::getStudioPaletteFolder() {
  TFilePath fp = getSystemVarPathValue(getSystemVarPrefix() + "STUDIOPALETTE");
  if (fp == TFilePath())
    fp = getStuffDir() + TEnv::getSystemPathMap().at("STUDIOPALETTE");
  return fp;
}

TFilePath ToonzFolder::getFxPresetFolder() {
  TFilePath fp = getSystemVarPathValue(getSystemVarPrefix() + "FXPRESETS");
  if (fp == TFilePath())
    fp = getStuffDir() + TEnv::getSystemPathMap().at("FXPRESETS");
  return fp;
}

TFilePath ToonzFolder::getCacheRootFolder() {
  static enum STATE { FIRSTTIME, OK, NG } state = FIRSTTIME;
  std::wstring cacheDir =
      TSystem::writableLocation(TSystem::StandardLocation::Cache);
  if (state == FIRSTTIME) {
    if (makePath(cacheDir))
      state = OK;
    else
      state = NG;
  }
  return (state == OK) ? TFilePath(cacheDir) : TFilePath();
}

TFilePath ToonzFolder::getCrashReportFolder() {
  static enum STATE { FIRSTTIME, OK, NG } state = FIRSTTIME;
  std::wstring crashDir =
      TSystem::writableLocation(TSystem::StandardLocation::AppLocalData) +
      L"/crash";
  if (state == FIRSTTIME) {
    if (makePath(crashDir))
      state = OK;
    else
      state = NG;
  }
  return (state == OK) ? TFilePath(crashDir) : TFilePath();
}

TFilePath ToonzFolder::getProfileFolder() {
  TFilePath fp = getSystemVarPathValue(getSystemVarPrefix() + "PROFILES");
  if (fp == TFilePath())
    fp = getStuffDir() + TEnv::getSystemPathMap().at("PROFILES");
  return fp;
}

TFilePath ToonzFolder::getReslistPath(bool forCleanup) {
  return getConfigDir() + (forCleanup ? "cleanupreslist.txt" : "reslist.txt");
}

TFilePath ToonzFolder::getTemplateModuleDir() {
  // return getModulesDir() + getModuleName();
  return getModulesDir() + "settings";
}

TFilePath ToonzFolder::getMyModuleDir() {
  TFilePath fp(getTemplateModuleDir());
  return fp.withName(fp.getWideName() + L"." +
                     TSystem::getUserNameW());
}

TFilePath ToonzFolder::getModuleFile(TFilePath filename) {
  TFilePath fp = getMyModuleDir() + filename;
  if (TFileStatus(fp).doesExist()) return fp;
  fp = getTemplateModuleDir() + filename;
  return fp;
}

TFilePath ToonzFolder::getModuleFile(std::string fn) {
  return ToonzFolder::getModuleFile(TFilePath(fn));
}

// turtle
TFilePath ToonzFolder::getRoomsDir() {
  return getProfileFolder() + "layouts/rooms";
}

TFilePath ToonzFolder::getTemplateRoomsDir() {
  return getRoomsDir() +
         Preferences::instance()->getStringValueW(CurrentRoomChoice);
  // TFilePath fp(getMyModuleDir() + TFilePath(mySettingsFileName));
  // return getRoomsDir() + getModuleName();
}

TFilePath ToonzFolder::getMyRoomsDir() {
  // TFilePath fp(getTemplateRoomsDir());
  TFilePath fp(getProfileFolder());
  return fp.withName(
      fp.getWideName() + L"/layouts/personal/" +
      Preferences::instance()->getStringValueW(CurrentRoomChoice) + L"." +
      TSystem::getUserNameW());
}

TFilePath ToonzFolder::getRoomsFile(TFilePath filename) {
  TFilePath fp = getMyRoomsDir() + filename;
  if (TFileStatus(fp).doesExist()) return fp;
  fp = getTemplateRoomsDir() + filename;
  return fp;
}

TFilePath ToonzFolder::getRoomsFile(std::string fn) {
  return ToonzFolder::getRoomsFile(TFilePath(fn));
}

//===================================================================

FolderListenerManager::FolderListenerManager() {}

//-------------------------------------------------------------------

FolderListenerManager::~FolderListenerManager() {}

//-------------------------------------------------------------------

FolderListenerManager *FolderListenerManager::instance() {
  static FolderListenerManager _instance;
  return &_instance;
}

//-------------------------------------------------------------------

void FolderListenerManager::notifyFolderChanged(const TFilePath &path) {
  for (std::set<Listener *>::iterator i = m_listeners.begin();
       i != m_listeners.end(); ++i)
    (*i)->onFolderChanged(path);
}

//-------------------------------------------------------------------

void FolderListenerManager::addListener(Listener *listener) {
  m_listeners.insert(listener);
}

//-------------------------------------------------------------------

void FolderListenerManager::removeListener(Listener *listener) {
  m_listeners.erase(listener);
}
