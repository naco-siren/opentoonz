#pragma once

// The engine for a program that holds the core's own objects: the desktop
// application, whose scene is its own, is edited all the time and outlives
// every use of the engine (step 20.1b of doc/nexttoonz_core_noqt.md, decision
// Q20.1-B). Not for anyone else, and apart from the other headers for that
// reason: they know no class of the core.

#include "engine/ntexport.h"
#include "engine/ntscene.h"
#include "engine/ntstatus.h"

class ToonzScene;
class TXsheet;

namespace nt {

class Engine;

class NT_ENGINE_API SceneAccess final {
public:
  // A Scene over the program's scene, to render and save it; the caller
  // deletes it, which leaves the program's scene alone, and deletes it before
  // that one. Nothing is read, set or copied here: what was edited since
  // shows in frameCount(), camera(), output() and in renders. Only the
  // strings (name(), path(), projectName(), output().path) are those of this
  // moment, so adopt it anew for each use.
  // The program has made it the scene of the colour styles
  // (TImageStyle::setCurrentScene()), and the engine does not touch that.
  // Null, and *status says why, on failure (invalidArgument: no scene, or a
  // levels engine). It is not cleaned up (Scene::newCleanupJob()) in this
  // version.
  static Scene *adopt(Engine *engine, ToonzScene *scene,
                      Status *status) noexcept;

  // Reads the scene file at path (UTF-8) into scene, a new one of the
  // program's, with its levels (ToonzScene::load()). Only that: unlike
  // Engine::openScene() it sets no camera size, file path properties or
  // scene of the colour styles, and leaves the levels' premultiply options of
  // old scenes; those are the program's to see to.
  // The errors say what went wrong, and the scene is then as far as it was
  // read, which the program may go on with, as the application does:
  // badInput, with the reader's message; internal for anything else.
  static Status load(Engine *engine, ToonzScene *scene,
                     const char *path) noexcept;

  // The same with a copy of a scene: it is read from copy and becomes the scene
  // of path, which need not be there; path null or empty: one that was never
  // saved (ToonzScene::loadCopy()).
  static Status loadCopy(Engine *engine, ToonzScene *scene, const char *copy,
                         const char *path) noexcept;

  // Saves one xsheet of the scene as a scene of its own
  // (ToonzScene::save()'s subxsh); the scene keeps its path. path is needed.
  // The errors are Scene::save()'s.
  static Status saveSubXsheet(Scene *scene, TXsheet *xsheet, const char *path,
                              const SaveOptions &options) noexcept;

  SceneAccess() = delete;
};

}  // namespace nt
