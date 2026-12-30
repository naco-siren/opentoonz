#include "shell/shelldocument.h"
#include "shell/shellapplication.h"
#include "shell/shelltimeline.h"

#include "engine/ntengine.h"
#include "engine/ntscene.h"
#include "engine/ntsceneaccess.h"
#include "engine/ntstatus.h"

#include "tools/tool.h"
#include "tools/toolcommandids.h"

#include "toonz/cleanupparameters.h"
#include "toonz/fullcolorpalette.h"
#include "toonz/imagemanager.h"
#include "toonz/imagestyles.h"
#include "toonz/levelproperties.h"
#include "toonz/levelset.h"
#include "toonz/preferences.h"
#include "toonz/sceneproperties.h"
#include "toonz/sceneresources.h"
#include "toonz/tcamera.h"
#include "toonz/toonzscene.h"
#include "toonz/tselection.h"
#include "toonz/tpalettehandlecore.h"
#include "toonz/tproject.h"
#include "toonz/txshlevel.h"
#include "toonz/txshsimplelevel.h"

#include "tcontenthistory.h"
#include "tconvert.h"
#include "tsystem.h"
#include "ttranslatabletext.h"
#include "tundo.h"

#include <algorithm>
#include <memory>
#include <vector>

#define TEXT_OF(text) uiText("QObject", QT_TRANSLATE_NOOP("QObject", text))

//-----------------------------------------------------------------------------

ShellDocument::ShellDocument(ShellApplication &app, nt::Engine &engine,
                             Host &host)
    : m_app(app), m_engine(engine), m_host(host) {
  // the project of the scenes that are in none, as the application's main()
  TProjectManager::instance()->createSandboxIfNeeded();
}

ToonzScene *ShellDocument::scene() const {
  return m_app.getCurrentScene()->getScene();
}

std::wstring ShellDocument::name() const {
  return scene() ? scene()->getSceneName() : std::wstring();
}

bool ShellDocument::isModified() const {
  if (!scene()) return false;
  if (m_app.getCurrentScene()->getDirtyFlag()) return true;
  if (FullColorPalette::instance()->getDirtyFlag()) return true;
  std::vector<std::wstring> names;
  SceneResources(scene(), nullptr).getDirtyResources(names);
  return !names.empty();
}

//-----------------------------------------------------------------------------

bool ShellDocument::mayLeave() {
  if (!isModified()) return true;
  switch (m_host.askToSave(name())) {
  case Host::Answer::Save:
    return save();
  case Host::Answer::DontSave:
    return true;
  default:
    return false;
  }
}

// What still points into the scene goes before it does
void ShellDocument::letGoOfScene() {
  if (TTool *tool = m_app.getCurrentTool()->getTool()) tool->reset();
  TSelection::setCurrent(nullptr);
  ShellTimeline::forgetCopiedCells();
  m_app.getCurrentLevel()->setLevel(nullptr);
  m_app.getPaletteController()->getCurrentLevelPalette()->setPalette(nullptr);
  TUndoManager::manager()->reset();
  ImageManager::instance()->clear();
  FullColorPalette::instance()->clear();
  if (m_settled) m_settled();
}

void ShellDocument::show(ToonzScene *scene) {
  m_app.getCurrentScene()->setScene(scene);
  m_app.getCurrentScene()->notifyNameSceneChange();
  m_app.getCurrentFrame()->setFrame(0);
  m_app.getCurrentColumn()->setColumnIndex(0);
  m_app.getCurrentXsheet()->notifyXsheetSoundChanged();
  m_app.getCurrentObject()->setIsSpline(false);
  CleanupParameters::GlobalParameters.assign(
      scene->getProperties()->getCleanupParameters());
}

//-----------------------------------------------------------------------------

// IoCmd::newScene()
bool ShellDocument::newScene() {
  if (!mayLeave()) return false;
  beginNewScene();
  return true;
}

void ShellDocument::beginNewScene() {
  letGoOfScene();

  ToonzScene *scene = new ToonzScene();
  TImageStyle::setCurrentScene(scene);
  const double dpi = 120;
  TCamera *camera  = scene->getCurrentCamera();
  camera->setRes(TDimension(1920, 1080));
  camera->setSize(TDimensionD(1920 / dpi, 1080 / dpi));
  scene->getProperties()->setBgColor(TPixel32::White);
  TProjectManager::instance()->initializeScene(scene);
  if (Preferences::instance()->getPixelsOnly()) {
    camera               = scene->getCurrentCamera();
    const TDimension res = camera->getRes();
    camera->setSize(TDimensionD(res.lx / dpi, res.ly / dpi));
  }
  m_app.getPaletteController()->assignCleanupPalette(
      scene->getProperties()
          ->getCleanupParameters()
          ->m_cleanupPalette.getPointer());
  show(scene);
  m_app.getCurrentScene()->notifySceneChanged();
  m_app.getCurrentScene()->setDirtyFlag(false);
  TUndoManager::manager()->reset();
  m_app.disposeOfOldScene();
}

//-----------------------------------------------------------------------------

void ShellDocument::giveProject(ToonzScene *scene, const TFilePath &path) {
  if (scene->getProject()) return;
  auto project = std::make_shared<TProject>();
  project->setFolder("project", path);
  scene->setProject(project);
}

void ShellDocument::tellProblems(const nt::Status &status,
                                 const std::wstring &name) {
  if (status.code() == nt::Code::badInput)
    m_host.tell(withArgs(TEXT_OF("There were problems loading the scene "
                                 "%1.\nDetails:\n\n%2"),
                         {name, ::to_wstring(status.message())}));
  else if (!status.ok())
    m_host.tell(withArgs(TEXT_OF("There were problems loading the scene "
                                 "%1.\n Some files may be missing."),
                         {name}));
}

//-----------------------------------------------------------------------------

bool ShellDocument::openCopy(const TFilePath &copy, const TFilePath &path,
                             const TFilePath &project,
                             const std::function<void(ToonzScene *)> &restore) {
  if (!mayLeave()) return false;
  TProjectManager *projects = TProjectManager::instance();
  TFilePath projectPath     = project;
  if (!path.isEmpty())
    if (const auto own = projects->loadSceneProject(path))
      projectPath = own->getProjectPath();
  if (TProject::isAProjectPath(projectPath) &&
      TSystem::doesExistFileOrLevel(projectPath) &&
      projectPath != projects->getCurrentProjectPath())
    projects->setCurrentProjectPath(projectPath);

  letGoOfScene();
  std::unique_ptr<ToonzScene> scene(new ToonzScene());
  TImageStyle::setCurrentScene(scene.get());
  const std::string pathText = ::to_string(path.getWideString());
  const nt::Status status    = nt::SceneAccess::loadCopy(
      &m_engine, scene.get(), ::to_string(copy.getWideString()).c_str(),
      pathText.c_str());
  std::wstring error;
  if (status.ok()) {
    giveProject(scene.get(), path);
    try {
      restore(scene.get());
    } catch (const TException &e) {
      error = e.getMessage();
    } catch (...) {
      error = copy.getWideString();
    }
  }
  if (!status.ok() || !error.empty()) {
    // half of it would be taken for all of it: the copy stays as it is
    if (status.ok())
      m_host.tell(
          withArgs(TEXT_OF("The scene could not be recovered: %1"), {error}));
    else
      tellProblems(status, copy.getWideString());
    beginNewScene();
    return false;
  }
  show(scene.release());
  m_app.getCurrentScene()->setDirtyFlag(true);
  m_app.getPaletteController()->editLevelPalette();
  m_app.disposeOfOldScene();
  return true;
}

//-----------------------------------------------------------------------------

// IoCmd::loadScene()
bool ShellDocument::open(const TFilePath &file) {
  TFilePath path = file;
  if (path.getType() == "") path = path.withType("tnz");
  const std::wstring name = path.getWideString();
  if (path.getType() != "tnz") {
    m_host.tell(
        withArgs(TEXT_OF("File %1 doesn't look like a TOONZ Scene"), {name}));
    return false;
  }
  if (!TSystem::doesExistFileOrLevel(path)) {
    m_host.tell(withArgs(TEXT_OF("The scene %1 doesn't exist."), {name}));
    return false;
  }

  // what a save that was interrupted has left
  const TFilePath temp(name + L".tmp");
  const bool isThereTemp = TSystem::doesExistFileOrLevel(temp);
  if (isThereTemp &&
      !m_host.askToContinue(withArgs(
          TEXT_OF("A prior save of Scene '%1' was critically interrupted. \n\
\nA partial save file was generated and changes may be manually salvaged from '%2'.\n\
\nDo you wish to continue loading the last good save or stop and try to salvage the prior save?"),
          {name, temp.getWideString()})))
    return false;
  if (!mayLeave()) return false;
  if (isThereTemp) TSystem::removeFileOrLevel(temp);

  // the scene's own project becomes the current one: there is no importing
  TProjectManager *projects = TProjectManager::instance();
  if (auto project = projects->loadSceneProject(path)) {
    if (!project->isCurrent())
      projects->setCurrentProjectPath(project->getProjectPath());
  } else
    m_host.tell(withArgs(
        TEXT_OF("It is not possible to load the scene %1 because it does not "
                "belong to any project.\n"
                "Please delete scenes.xml if this scene dones't belong to any "
                "project."),
        {name}));

  letGoOfScene();
  ToonzScene *scene = new ToonzScene();
  TImageStyle::setCurrentScene(scene);
  const nt::Status status =
      nt::SceneAccess::load(&m_engine, scene, ::to_string(name).c_str());
  giveProject(scene, path);
  show(scene);
  m_app.getCurrentScene()->setDirtyFlag(false);

  // as far as it was read, it is open
  tellProblems(status, name);

  std::vector<TXshLevel *> levels;
  scene->getLevelSet()->listLevels(levels);
  bool isAnyForbidden = false;
  std::wstring changed;
  // V1.4 = 71.0, V1.5 = 71.1
  const bool isOld = scene->getVersionNumber() < VersionNumber(71, 1);
  for (TXshLevel *level : levels) {
    TXshSimpleLevel *sl = level ? level->getSimpleLevel() : nullptr;
    if (!sl) continue;
    LevelProperties *properties = sl->getProperties();
    if (properties->isForbidden()) isAnyForbidden = true;
    if (isOld && sl->getPath().getType() == "png" &&
        properties->doPremultiply()) {
      properties->setDoPremultiply(false);
      changed += (changed.empty() ? L"" : L", ") + sl->getName();
    }
  }
  if (isAnyForbidden)
    m_host.tell(withArgs(
        TEXT_OF("There were problems loading the scene %1.\nSome levels have "
                "not been loaded because their version is not supported"),
        {name}));
  if (!changed.empty()) {
    m_host.tell(
        withArgs(TEXT_OF("The Premultiply options in the following levels "
                         "are disabled, since PNG files are premultiplied "
                         "on loading in the current version: %1"),
                 {changed}));
    m_app.getCurrentScene()->setDirtyFlag(true);
  }

  m_app.getPaletteController()->editLevelPalette();
  m_app.disposeOfOldScene();
  return true;
}

//-----------------------------------------------------------------------------

bool ShellDocument::save() {
  if (!scene()) return false;
  if (!scene()->isUntitled())
    return write(scene()->decodeFilePath(scene()->getScenePath()));
  TFilePath path;
  return m_host.askWhereToSave(path) && saveAs(path);
}

bool ShellDocument::saveAs(const TFilePath &file) {
  if (!scene()) return false;
  TFilePath path = file;
  if (path.getType() == "") path = path.withType("tnz");
  if (path.getType() != "tnz") {
    m_host.tell(withArgs(TEXT_OF("%1 has an invalid file extension."),
                         {path.getWideString()}));
    return false;
  }

  // the levels in the scene's own folder would have to be copied, which this
  // shell cannot do yet
  const TFilePath folder = path.getParentDir();
  const TFilePath oldFolder =
      scene()->decodeFilePath(scene()->getScenePath()).getParentDir();
  if (folder != oldFolder) {
    std::vector<TXshLevel *> levels;
    scene()->getLevelSet()->listLevels(levels);
    std::wstring names;
    for (TXshLevel *level : levels)
      if (!level->getPath().isEmpty() &&
          TFilePath("$scenefolder").isAncestorOf(level->getPath()))
        names += L"    " + level->getName() + L"\n";
    if (!names.empty()) {
      m_host.tell(
          TEXT_OF(
              "The following level(s) use path with $scenefolder alias.\n\n") +
          names +
          L"\nThe scene cannot be saved in another folder in this version.");
      return false;
    }
  }
  return write(path);
}

//-----------------------------------------------------------------------------

// IoCmd::saveAll()
bool ShellDocument::write(const TFilePath &path) {
  if (m_isSaving) return false;
  const TFileStatus folder(path.getParentDir());
  if (!folder.doesExist() || !folder.isWritable()) {
    m_host.tell(withArgs(TEXT_OF("%1 is an invalid path."),
                         {path.getParentDir().getWideString()}));
    return false;
  }
  m_isSaving = true;

  ToonzScene *scene     = this->scene();
  TSceneHandleCore *app = m_app.getCurrentScene();
  if (app->getDirtyFlag()) scene->getContentHistory(true)->modifiedNow();

  // a .cln file may have been read into these: they go into the scene file
  CleanupParameters *cp = scene->getProperties()->getCleanupParameters();
  CleanupParameters before(*cp);
  cp->assign(&CleanupParameters::GlobalParameters, false);
  nt::Status status;
  {
    std::unique_ptr<nt::Scene> adopted(
        nt::SceneAccess::adopt(&m_engine, scene, &status));
    if (adopted)
      status = adopted->save(::to_string(path.getWideString()).c_str(),
                             nt::SaveOptions());
  }
  cp->assign(&before, false);

  if (status.ok()) {
    app->setDirtyFlag(false);
    app->notifyNameSceneChange();
  } else
    m_host.tell(
        status.code() == nt::Code::environment
            ? ::to_wstring(status.message())
            : withArgs(TEXT_OF("Couldn't save %1"), {path.getWideString()}));

  // the levels in any case: as much as possible is saved
  const bool areLevelsWritten = writeLevels();
  m_isSaving                  = false;
  if (!status.ok() || !areLevelsWritten) return false;
  if (m_settled) m_settled();
  return true;
}

// IoCmd::saveNonSceneFiles()
bool ShellDocument::writeLevels() {
  ToonzScene *scene = this->scene();
  SceneResources resources(scene, nullptr);
  bool isDone = false;
  try {
    // says which could not be written (the core's reportWarning())
    isDone = resources.save(scene->getScenePath(), true);
    if (isDone) resources.updatePaths();
    FullColorPalette::instance()->savePalette(scene);
  } catch (...) {
    isDone = false;
    m_host.tell(TEXT_OF("Couldn't save all scene resources."));
  }
  if (!isDone) m_app.getCurrentScene()->setDirtyFlag(true);
  m_app.getCurrentLevel()->notifyLevelTitleChange();
  m_app.getCurrentPalette()->notifyPaletteTitleChanged();
  return isDone;
}

//-----------------------------------------------------------------------------

void ShellDocument::close() {
  if (!scene()) return;
  letGoOfScene();
  m_app.getCurrentScene()->setScene(nullptr);
  m_app.disposeOfOldScene();
}

//-----------------------------------------------------------------------------

bool ShellDocument::undo() {
  if (m_isSaving || m_app.areCellsDragged()) return false;
  TTool *tool = m_app.getCurrentTool()->getTool();
  if (tool && !tool->isUndoable()) return false;
  return TUndoManager::manager()->undo();
}

bool ShellDocument::redo() {
  if (m_isSaving || m_app.areCellsDragged()) return false;
  // the Qt application does not ask the tool here
  TTool *tool = m_app.getCurrentTool()->getTool();
  if (tool && !tool->isUndoable()) return false;
  return TUndoManager::manager()->redo();
}

//-----------------------------------------------------------------------------

// Past the last frame as well: that is where the next drawing is made
void ShellDocument::stepFrame(int by) {
  TFrameHandleCore *frame = m_app.getCurrentFrame();
  frame->setFrame(std::max(0, frame->getFrame() + by));
}

void ShellDocument::stepColumn(int by) {
  TColumnHandleCore *column = m_app.getCurrentColumn();
  column->setColumnIndex(std::max(0, column->getColumnIndex() + by));
}
