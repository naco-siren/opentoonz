// Cleanup (step 11.2b of doc/nexttoonz_core_noqt.md): what tcleanup's main()
// and its helpers did between opening the scene and saving it, line for
// line, with their quirks; known issue 67 (-overwriteNoPaint on a cleaned
// level gives up) included. Known issue 66 (the default cleanup palette's
// path ended in a space) is fixed (step 11.2c). What tcleanup printed, wrote
// into tcleanup.log or sent to the app is the shell's: every such line is a
// report here, in the order it was printed.

#include "engine/ntcleanupjob.h"
#include "engine/ntengine.h"
#include "engine/ntscene.h"
#include "ntengine_p.h"

#include "tconvert.h"
#include "texception.h"
#include "tfilepath.h"
#include "tfilepath_io.h"
#include "timagecache.h"
#include "tpalette.h"
#include "tstream.h"
#include "tsystem.h"
#include "ttoonzimage.h"
#include "trasterimage.h"

#include "toonz/cleanupparameters.h"
#include "toonz/filepathproperties.h"
#include "toonz/levelproperties.h"
#include "toonz/levelupdater.h"
#include "toonz/preferences.h"
#include "toonz/sceneproperties.h"
#include "toonz/tcleanupper.h"
#include "toonz/toonzfolders.h"
#include "toonz/toonzscene.h"
#include "toonz/tproject.h"
#include "toonz/txsheet.h"
#include "toonz/txshcell.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txshcolumn.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshsimplelevel.h"

#include <exception>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace nt {

using namespace detail;

struct CleanupJob::Imp {
  const EngineConfig *m_config = nullptr;
  // a scene's cleanup: its scene; a settings file's: the scene made for it
  ToonzScene *m_scene = nullptr;
  std::unique_ptr<ToonzScene> m_ownScene;
  TFilePath m_settingsPath;  // a settings file's cleanup
  std::shared_ptr<TProject> m_project;
  std::string m_projectName;

  bool m_onlyVisible = false, m_overwriteAll = false, m_overwriteNoPaint = false;
  CleanupFunction m_callback = nullptr;
  void *m_context            = nullptr;
  bool m_ran = false, m_stopped = false;
  int m_levelsDone = 0;

  // tcleanup's GlobalParameters and CurrentSettingsFile
  CleanupParameters m_globalParameters;
  TFilePath m_currentSettingsFile;

  void send(CleanupReport report) {
    if (m_callback) m_callback(m_context, report);
  }
  void note(CleanupEvent event, const std::string &text) {
    CleanupReport report;
    report.event = event;
    report.text  = text.c_str();
    send(report);
  }

  ~Imp() {
    if (m_ownScene && currentScene() == m_ownScene.get())
      setCurrentScene(nullptr);
  }

  void loadSettings(const TFilePath &settingsFile, CleanupParameters *cp);
  void restoreGlobalSettings(CleanupParameters *cp);
  void addCleanupDefaultPalette(TXshSimpleLevel *sl);
  void cleanupLevel(TXshSimpleLevel *xl, const std::set<TFrameId> &fids,
                    bool overwrite, const TFilePath &target);
  bool loadSettingsLevel(Status &status);
  Status cleanup();
};

namespace {

std::string text(const TFilePath &fp) { return toUtf8(fp); }
std::string text(const std::wstring &w) { return ::to_string(w); }

// what "cout << fid" wrote
std::string streamed(const TFrameId &fid) {
  std::ostringstream os;
  os << fid;
  return os.str();
}

// tcleanup's prepareToCleanup()
void prepareToCleanup(TXshSimpleLevel *xl) {
  if (xl->getProperties()->getSubsampling() != 1) {
    xl->getProperties()->setSubsampling(1);
    xl->invalidateFrames();
  }
}

// tcleanup's searchLevelsToCleanup(): the levels of the xsheet and its
// sub-xsheets with a scanned path (tlv), full raster or tzi, by name
void searchLevelsToCleanup(
    std::vector<std::pair<TXshSimpleLevel *, std::set<TFrameId>>> &levels,
    TXsheet *xsh, bool selectedOnly) {
  std::map<std::wstring, TXshSimpleLevel *> levelTable;
  std::map<std::wstring, std::set<TFrameId>> framesTable;

  std::set<TXsheet *> visited;
  std::vector<TXsheet *> xsheets;
  xsheets.push_back(xsh);
  visited.insert(xsh);
  while (!xsheets.empty()) {
    TXsheet *xsh = xsheets.back();
    xsheets.pop_back();
    for (int c = 0; c < xsh->getColumnCount(); c++) {
      TXshColumn *column = xsh->getColumn(c);
      if (!column || column->isEmpty()) continue;
      int r0 = 0, r1 = -1;
      xsh->getCellRange(c, r0, r1);
      for (int r = r0; r <= r1; r++) {
        TXshCell cell = xsh->getCell(r, c);
        if (cell.isEmpty()) continue;
        if (TXshSimpleLevel *sl = cell.m_level->getSimpleLevel()) {
          // checked here, not above: the level is left out but not saved
          // (the levels' updater would otherwise back up and delete
          // originals it did not process)
          if (selectedOnly && !column->isPreviewVisible()) {
            sl->setDirtyFlag(false);
            continue;
          }
          int ltype = sl->getType();
          if ((ltype == TZP_XSHLEVEL && sl->getScannedPath() != TFilePath()) ||
              ltype == OVL_XSHLEVEL || ltype == TZI_XSHLEVEL) {
            std::wstring levelName = sl->getName();
            levelTable[levelName]  = sl;
            framesTable[levelName].insert(cell.m_frameId);
          }
        } else if (TXshChildLevel *cl = cell.m_level->getChildLevel()) {
          TXsheet *subXsh = cl->getXsheet();
          if (visited.count(subXsh) == 0) {
            visited.insert(subXsh);
            xsheets.push_back(subXsh);
          }
        }
      }
    }
  }

  for (auto const &level : levelTable) {
    auto const it = framesTable.find(level.first);
    if (it == framesTable.end()) continue;
    levels.push_back(std::make_pair(level.second, it->second));
  }
}

}  // namespace

//------------------------------------------------------------------------------

void CleanupJob::Imp::loadSettings(const TFilePath &settingsFile,
                                   CleanupParameters *cp) {
  if (m_currentSettingsFile == TFilePath())  // the parameters were global
    m_globalParameters.assign(cp);
  m_currentSettingsFile = settingsFile;

  std::unique_ptr<TIStream> is(new TIStream(settingsFile));
  int minor, major;
  std::string tagName;
  is->matchTag(tagName);
  if (tagName == "version") {
    *is >> major >> minor;
    is->matchEndTag();
    is->setVersion(VersionNumber(major, minor));
  } else
    is.reset(new TIStream(settingsFile));
  cp->loadData(*is, true);
}

void CleanupJob::Imp::restoreGlobalSettings(CleanupParameters *cp) {
  if (m_currentSettingsFile == TFilePath()) return;  // already global
  cp->assign(&m_globalParameters);
  m_currentSettingsFile = TFilePath();
}

// tcleanup's addCleanupDefaultPalette(). Its path ended in a space, so the
// default palette was never found and its styles never added, unlike the
// app's Cleanup room (known issue 66, fixed in step 11.2c: decision of
// 2026-11-30).
void CleanupJob::Imp::addCleanupDefaultPalette(TXshSimpleLevel *sl) {
  TFilePath palettePath =
      ToonzFolder::getStudioPaletteFolder() +
      "Global Palettes\\Default Palettes\\Cleanup_Palette.tpl";
  TFileStatus pfs(palettePath);

  if (!pfs.doesExist() || !pfs.isReadable()) {
    note(CleanupEvent::note, "CleanupDefaultPalette file: " +
                                 text(palettePath.getWideString()) +
                                 " is not found!");
    return;
  }

  TIStream is(palettePath);
  if (!is) {
    note(CleanupEvent::note, "CleanupDefaultPalette file: failed to get TIStream");
    return;
  }

  std::string tagName;
  if (!is.matchTag(tagName) || tagName != "palette") {
    note(CleanupEvent::note, "CleanupDefaultPalette file: This is not palette file");
    return;
  }

  std::string gname;
  is.getTagParam("name", gname);
  std::unique_ptr<TPalette> defaultPalette(new TPalette());
  defaultPalette->loadData(is);

  sl->getPalette()->setIsCleanupPalette(false);

  TPalette::Page *dstPage = sl->getPalette()->getPage(0);
  TPalette::Page *srcPage = defaultPalette->getPage(0);

  for (int srcIndexInPage = 0; srcIndexInPage < srcPage->getStyleCount();
       srcIndexInPage++) {
    int id = srcPage->getStyleId(srcIndexInPage);

    bool isUsedInCleanupPalette = false;
    for (int dstIndexInPage = 0; dstIndexInPage < dstPage->getStyleCount();
         dstIndexInPage++) {
      if (dstPage->getStyleId(dstIndexInPage) == id) {
        isUsedInCleanupPalette = true;
        break;
      }
    }
    if (isUsedInCleanupPalette) continue;

    int addedId =
        sl->getPalette()->addStyle(srcPage->getStyle(srcIndexInPage)->clone());
    dstPage->addStyle(addedId);
    // a studio palette's default palette: no global names
    sl->getPalette()->getStyle(addedId)->setGlobalName(L"");
    sl->getPalette()->getStyle(addedId)->setOriginalName(L"");
  }
}

// tcleanup's cleanupLevel()
void CleanupJob::Imp::cleanupLevel(TXshSimpleLevel *xl,
                                   const std::set<TFrameId> &fidsInXsheet,
                                   bool overwrite, const TFilePath &target) {
  ToonzScene *scene = m_scene;
  prepareToCleanup(xl);

  TCleanupper *cl = TCleanupper::instance();

  TFilePath fp = scene->decodeFilePath(xl->getPath());
  TSystem::touchParentDir(fp);
  {
    std::string level = text(xl->getName()), path = text(fp),
                coded = text(xl->getPath()), targetText = text(target);
    CleanupReport report;
    report.event     = CleanupEvent::level;
    report.level     = level.c_str();
    report.path      = path.c_str();
    report.codedPath = coded.c_str();
    report.target    = targetText.c_str();
    send(report);
  }
  LevelUpdater updater(xl);
  bool firstImage = true;
  for (auto const &fid : fidsInXsheet) {
    std::string shown = streamed(fid), expanded = fid.expand();
    CleanupReport report;
    report.event   = CleanupEvent::frame;
    report.frameId = shown.c_str();
    report.text    = expanded.c_str();
    send(report);
    int status = xl->getFrameStatus(fid);

    if (0 != (status & TXshSimpleLevel::Cleanupped) && !overwrite) {
      report.event = CleanupEvent::skipped;
      send(report);
      continue;
    }
    CleanupParameters *params = scene->getProperties()->getCleanupParameters();
    // without line processing, the original sampled image
    bool toBeLineProcessed = params->m_lineProcessingMode != lpNone;
    TRasterImageP original = xl->getFrameToCleanup(fid, toBeLineProcessed);
    if (!original) {
      note(CleanupEvent::missing, "    *error* missed frame");
      continue;
    }

    if (params->m_lineProcessingMode == lpNone) {
      TRasterImageP ri(original);
      cl->process(original, false, ri, false, true, true, nullptr,
                  ri->getRaster());
      updater.update(fid, ri);
      continue;
    }
    // the source dpi, once at the first frame of each level (a level
    // without dpi would otherwise get the cleanup camera's after its first
    // frame)
    if (firstImage) {
      TPointD dpi;
      original->getDpi(dpi.x, dpi.y);
      if (dpi.x == 0 && dpi.y == 0) dpi = xl->getProperties()->getDpi();
      cl->setSourceDpi(dpi);
    }

    CleanupPreprocessedImage *cpi;
    {
      TRasterImageP resampledImage;
      cpi = cl->process(original, firstImage, resampledImage);
    }

    TToonzImageP timage = cl->finalize(cpi, true);
    TPointD dpi(0, 0);
    timage->getDpi(dpi.x, dpi.y);
    if (dpi.x != 0 && dpi.y != 0) xl->getProperties()->setDpi(dpi);

    if (firstImage) addCleanupDefaultPalette(xl);
    firstImage = false;

    timage->setPalette(xl->getPalette());
    xl->setFrameStatus(fid, status | TXshSimpleLevel::Cleanupped);
    xl->setFrame(fid, timage);

    updater.update(fid, timage);

    // the frame's cache goes once it is done
    xl->invalidateFrame(fid);

    delete cpi;
  }
}

// a settings file's cleanup: its tif (or the sequence name..tif) loaded
// into a scene of its project and exposed in the first column
bool CleanupJob::Imp::loadSettingsLevel(Status &status) {
  m_ownScene.reset(new ToonzScene());
  m_scene = m_ownScene.get();
  setCurrentScene(m_scene);  // as tcleanup did for either mode
  try {
    m_scene->setProject(m_project);

    TFilePath tifImagePath = m_settingsPath.withType("tif");
    note(CleanupEvent::note,
         "tifImagePath : " + text(tifImagePath.getWideString()));
    if (!TFileStatus(tifImagePath).doesExist()) {
      tifImagePath =
          tifImagePath.getParentDir() + (tifImagePath.getName() + "..tif");
      note(CleanupEvent::note,
           "change the source path to : " + text(tifImagePath.getWideString()));
    } else
      note(CleanupEvent::note, "tif single image found");

    TXshLevel *xl = m_scene->loadLevel(tifImagePath);
    if (!xl) {
      note(CleanupEvent::note, "failed to load level");
      throw TException("Failed to load level.");
    }
    std::vector<TFrameId> dummy;
    int frameLength = m_scene->getXsheet()->exposeLevel(0, 0, xl, dummy);
    note(CleanupEvent::note,
         "expose done. frameLength : " + std::to_string(frameLength));
  } catch (...) {
    TImageCache::instance()->clear(true);
    status = Status(Code::badInput, ("can't read Cleanup Settings file " +
                                     text(m_settingsPath.getWideString()))
                                        .c_str());
    return false;
  }
  return true;
}

// tcleanup's main(), from the search of the levels to restoring the global
// settings
Status CleanupJob::Imp::cleanup() {
  Status status;
  if (!m_settingsPath.isEmpty() && !loadSettingsLevel(status)) return status;
  ToonzScene *scene = m_scene;

  std::vector<std::pair<TXshSimpleLevel *, std::set<TFrameId>>> levels;
  searchLevelsToCleanup(levels, scene->getXsheet(), m_onlyVisible);
  CleanupParameters *params = scene->getProperties()->getCleanupParameters();
  for (int i = 0; i < (int)levels.size(); i++) {
    bool overwrite = m_overwriteAll;

    TXshSimpleLevel *xl = levels[i].first->getSimpleLevel();
    if (!xl) continue;

    // the level's .cln, or the global settings
    TFilePath settingsFile =
        xl->getScannedPath().isEmpty() ? xl->getPath() : xl->getScannedPath();
    settingsFile =
        scene->decodeFilePath(settingsFile).withNoFrame().withType("cln");
    if (TFileStatus(settingsFile).doesExist())
      loadSettings(settingsFile, params);
    else
      restoreGlobalSettings(params);

    TCleanupper::instance()->setParameters(params);

    bool lineProcessing = (params->m_lineProcessingMode != lpNone);
    int ltype           = xl->getType();

    // the target path
    TFilePath targetPath = xl->getPath();
    if (ltype != TZP_XSHLEVEL) {
      if (lineProcessing)
        targetPath = targetPath.withParentDir(params->getPath(scene))
                         .withNoFrame()
                         .withType("tlv");
      else
        targetPath = targetPath.withParentDir(params->getPath(scene));
    } else
      targetPath = targetPath.withParentDir(params->getPath(scene));

    // writing over the no-paint copy only, when it makes them
    bool isReCleanup              = false;
    TFilePath originalLevelPath   = TFilePath();
    TFilePath actualTargetPath    = scene->decodeFilePath(targetPath);
    if (TSystem::doesExistFileOrLevel(actualTargetPath) &&
        Preferences::instance()->isSaveUnpaintedInCleanupEnable() &&
        m_overwriteNoPaint) {
      overwrite         = true;
      originalLevelPath = scene->codeFilePath(targetPath);
      isReCleanup       = true;
      // known issue 67: the coded path, relative to the current folder
      TFilePath nopaintDir = targetPath.getParentDir() + "nopaint";
      if (!TFileStatus(nopaintDir).doesExist()) {
        try {
          TSystem::mkDir(nopaintDir);
        } catch (...) {
          m_stopped = true;
          return status;  // tcleanup returned 0 here
        }
      }
      targetPath =
          targetPath.getParentDir() + "nopaint\\" +
          TFilePath(targetPath.getName() + "_np." + targetPath.getType());
    }

    if (lineProcessing) {
      if (ltype != TZP_XSHLEVEL)
        xl->makeTlv(targetPath);
      else if (targetPath != xl->getPath())
        xl->setPath(targetPath, false);
      xl->setPalette(
          TCleanupper::instance()->createToonzPaletteFromCleanupPalette());
    } else if (!params->getPath(scene).isEmpty()) {
      xl->setScannedPath(xl->getPath());
      xl->setPath(scene->codeFilePath(targetPath), false);
    }

    const std::set<TFrameId> &fidsInXsheet = levels[i].second;

    xl->load();
    cleanupLevel(xl, fidsInXsheet, overwrite, targetPath);

    std::vector<TFilePath> written;
    if (TFileStatus(actualTargetPath).doesExist())
      written.push_back(actualTargetPath);
    TFilePath levelPalettePath =
        actualTargetPath.getParentDir() +
        TFilePath(actualTargetPath.getName() + ".tpl");
    if (TFileStatus(levelPalettePath).doesExist())
      written.push_back(levelPalettePath);

    // the copy without paint, in nopaint/
    if (Preferences::instance()->isSaveUnpaintedInCleanupEnable() &&
        !isReCleanup) {
      TFilePath nopaintDir = actualTargetPath.getParentDir() + "nopaint";
      if (!TFileStatus(nopaintDir).doesExist()) {
        try {
          TSystem::mkDir(nopaintDir);
        } catch (...) {
          note(CleanupEvent::error,
               "Can't make directory  " + nopaintDir.getName());
        }
      }

      TFilePath unpaintedLevelPath =
          actualTargetPath.getParentDir() + "nopaint\\" +
          TFilePath(targetPath.getName() + "_np." + targetPath.getType());

      if (TFileStatus(actualTargetPath).doesExist() &&
          (!TFileStatus(unpaintedLevelPath).doesExist() || m_overwriteAll) &&
          xl) {
        // as the app's cleanup: a copy of the result
        TSystem::copyFile(unpaintedLevelPath, actualTargetPath);
        TFilePath unpaintedLevelPalettePath =
            levelPalettePath.getParentDir() + "nopaint\\" +
            TFilePath(levelPalettePath.getName() + "_np." +
                      levelPalettePath.getType());
        TSystem::copyFile(unpaintedLevelPalettePath, levelPalettePath);
        written.push_back(unpaintedLevelPath);
        written.push_back(unpaintedLevelPalettePath);
      }
    } else if (isReCleanup) {
      // the xsheet keeps the original path, not the no-paint one
      xl->setPath(originalLevelPath);
    }

    std::string level = text(xl->getName()), files;
    for (const TFilePath &f : written) files += text(f) + "\n";
    CleanupReport report;
    report.event = CleanupEvent::levelDone;
    report.level = level.c_str();
    report.files = files.c_str();
    send(report);
    ++m_levelsDone;
  }

  restoreGlobalSettings(params);
  return status;
}

//==============================================================================

CleanupJob::CleanupJob(Imp *imp) noexcept : m_imp(imp) {}

CleanupJob::~CleanupJob() { delete m_imp; }

CleanupJob *Scene::newCleanupJob(Status *status) noexcept {
  if (status) *status = Status();
  if (m_imp->m_fileOnly || m_imp->m_config->use == EngineUse::levels) {
    report(status, Code::invalidArgument,
           "a cleanup needs a scene opened in its project, in an engine for "
           "scenes or renders");
    return nullptr;
  }
  CleanupJob::Imp *imp = new CleanupJob::Imp;
  imp->m_config        = m_imp->m_config;
  imp->m_scene         = m_imp->m_scene.get();
  imp->m_projectName   = m_imp->m_projectName;
  return new CleanupJob(imp);
}

CleanupJob *Engine::newCleanupJob(const char *settingsPath,
                                  Status *status) noexcept {
  if (status) *status = Status();
  if (!settingsPath || !*settingsPath) {
    report(status, Code::invalidArgument, "no settings file");
    return nullptr;
  }
  if (m_imp->m_config.use == EngineUse::levels) {
    report(status, Code::invalidArgument,
           "a levels engine does not clean up");
    return nullptr;
  }
  try {
    TFilePath fp = fromUtf8(settingsPath);
    auto project = TProjectManager::instance()->loadSceneProject(fp);
    if (!project) {
      report(status, Code::badInput, "Couldn't find the project");
      return nullptr;
    }
    // as for a scene in a project
    FilePathProperties *fpProp = project->getFilePathProperties();
    TFilePath::setFilePathProperties(
        fpProp->useStandard(), fpProp->acceptNonAlphabetSuffix(),
        fpProp->letterCountForSuffix(), fpProp->noSeparatorFormatAllowed());
    std::unique_ptr<CleanupJob::Imp> imp(new CleanupJob::Imp);
    imp->m_config       = &m_imp->m_config;
    imp->m_settingsPath = fp;
    imp->m_project      = project;
    imp->m_projectName  = ::to_string(project->getName().getWideName());
    return new CleanupJob(imp.release());
  } catch (TException &e) {
    report(status, Code::internal, ::to_string(e.getMessage()));
  } catch (std::exception &e) {
    report(status, Code::internal, e.what());
  } catch (...) {
    report(status, Code::internal, "unknown exception");
  }
  return nullptr;
}

void CleanupJob::setOnlyVisible(bool on) noexcept { m_imp->m_onlyVisible = on; }
void CleanupJob::setOverwriteAll(bool on) noexcept {
  m_imp->m_overwriteAll = on;
}
void CleanupJob::setOverwriteNoPaint(bool on) noexcept {
  m_imp->m_overwriteNoPaint = on;
}
void CleanupJob::setReportCallback(CleanupFunction function,
                                   void *context) noexcept {
  m_imp->m_callback = function;
  m_imp->m_context  = context;
}

const char *CleanupJob::projectName() const noexcept {
  return m_imp->m_projectName.c_str();
}

Status CleanupJob::run() noexcept {
  if (m_imp->m_ran)
    return Status(Code::invalidArgument, "a cleanup job runs once");
  m_imp->m_ran = true;
  try {
    return m_imp->cleanup();
  } catch (TException &e) {
    return Status(Code::internal, ::to_string(e.getMessage()).c_str());
  } catch (std::exception &e) {
    return Status(Code::internal, e.what());
  } catch (...) {
    return Status(Code::internal, "unknown exception while cleaning up");
  }
}

bool CleanupJob::stopped() const noexcept { return m_imp->m_stopped; }
int CleanupJob::levelsDone() const noexcept { return m_imp->m_levelsDone; }

//==============================================================================

Status Scene::save(const char *path) noexcept {
  if (m_imp->m_fileOnly)
    return Status(Code::invalidArgument,
                  "a scene opened as a file only is not saved");
  try {
    TFilePath fp = fromUtf8(path && *path ? path : m_imp->m_path.c_str());
    m_imp->m_scene->save(fp);
    return Status();
  } catch (TException &e) {
    return Status(Code::internal, ::to_string(e.getMessage()).c_str());
  } catch (std::exception &e) {
    return Status(Code::internal, e.what());
  } catch (...) {
    return Status(Code::internal, "unknown exception while saving the scene");
  }
}

}  // namespace nt
