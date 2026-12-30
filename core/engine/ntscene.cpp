// Saving a scene (from ntcleanupjob.cpp, step 11.2b of
// doc/nexttoonz_core_noqt.md), and the scenes of a program that holds them
// itself (nt::SceneAccess, step 20.1b).

#include "engine/ntengine.h"
#include "engine/ntscene.h"
#include "engine/ntsceneaccess.h"
#include "ntengine_p.h"

#include "tconvert.h"
#include "texception.h"
#include "tfilepath.h"
#include "tsystem.h"

#include "toonz/toonzscene.h"
#include "toonz/tproject.h"

#include <exception>
#include <string>

namespace nt {

using namespace detail;

namespace {

Status saveScene(Scene::Imp *imp, TXsheet *xsheet, const char *path,
                 const SaveOptions &options) noexcept {
  if (imp->m_fileOnly)
    return Status(Code::invalidArgument,
                  "a scene opened as a file only is not saved");
  try {
    TFilePath fp = fromUtf8(path && *path ? path : imp->m_path.c_str());
    imp->m_scene->save(fp, xsheet, options.icon);
    return Status();
  } catch (TSystemException &e) {
    return Status(Code::environment, ::to_string(e.getMessage()).c_str());
  } catch (TException &e) {
    return Status(Code::internal, ::to_string(e.getMessage()).c_str());
  } catch (std::exception &e) {
    return Status(Code::internal, e.what());
  } catch (...) {
    return Status(Code::internal, "unknown exception while saving the scene");
  }
}

}  // namespace

Status Scene::save(const char *path) noexcept {
  return save(path, SaveOptions());
}

Status Scene::save(const char *path, const SaveOptions &options) noexcept {
  return saveScene(m_imp, nullptr, path, options);
}

//------------------------------------------------------------------------------

Scene *SceneAccess::adopt(Engine *engine, ToonzScene *scene,
                          Status *status) noexcept {
  if (status) *status = Status();
  if (!engine || !scene) {
    report(status, Code::invalidArgument, "no engine or no scene");
    return nullptr;
  }
  if (engine->use() == EngineUse::levels) {
    report(status, Code::invalidArgument,
           "a levels engine opens scenes as files only");
    return nullptr;
  }
  try {
    const TFilePath fp = scene->getScenePath();
    Scene::Imp *imp    = new Scene::Imp;
    imp->m_scene       = scene;
    imp->m_adopted     = true;
    imp->m_config      = &engine->m_imp->m_config;
    imp->m_name        = ::to_string(scene->getSceneName());
    imp->m_path        = toUtf8(fp);
    if (auto project = scene->getProject())
      imp->m_projectName = project->getName().getName();
    imp->m_outputPath = toUtf8(defaultOutputPath(scene));
    return new Scene(imp);
  } catch (TException &e) {
    report(status, Code::internal, ::to_string(e.getMessage()));
  } catch (std::exception &e) {
    report(status, Code::internal, e.what());
  } catch (...) {
    report(status, Code::internal, "unknown exception while adopting a scene");
  }
  return nullptr;
}

namespace {
template <class Load>
Status loadScene(Engine *engine, ToonzScene *scene, const char *path,
                 const Load &load) noexcept {
  if (!engine || !scene || !path || !*path)
    return Status(Code::invalidArgument, "no engine, no scene or no path");
  if (engine->use() == EngineUse::levels)
    return Status(Code::invalidArgument,
                  "a levels engine opens scenes as files only");
  try {
    load();
    return Status();
  } catch (TException &e) {
    return Status(Code::badInput, ::to_string(e.getMessage()).c_str());
  } catch (std::exception &e) {
    return Status(Code::internal, e.what());
  } catch (...) {
    return Status(Code::internal, "unknown exception while loading the scene");
  }
}
}  // namespace

Status SceneAccess::load(Engine *engine, ToonzScene *scene,
                         const char *path) noexcept {
  return loadScene(engine, scene, path, [&] { scene->load(fromUtf8(path)); });
}

Status SceneAccess::loadCopy(Engine *engine, ToonzScene *scene,
                             const char *copy, const char *path) noexcept {
  return loadScene(engine, scene, copy, [&] {
    scene->loadCopy(fromUtf8(copy), path ? fromUtf8(path) : TFilePath());
  });
}

Status SceneAccess::saveSubXsheet(Scene *scene, TXsheet *xsheet,
                                  const char *path,
                                  const SaveOptions &options) noexcept {
  if (!scene || !xsheet || !path || !*path)
    return Status(Code::invalidArgument, "no scene, no xsheet or no path");
  return saveScene(scene->m_imp, xsheet, path, options);
}

}  // namespace nt
