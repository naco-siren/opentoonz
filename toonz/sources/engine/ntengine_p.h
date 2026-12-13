#pragma once

// What the engine's sources share; not part of the API.

#include "engine/ntengine.h"
#include "engine/ntscene.h"
#include "engine/ntstatus.h"

#include "tfilepath.h"

#include <memory>
#include <string>

class ToonzScene;

namespace nt {

struct Engine::Imp {
  EngineConfig m_config;
  std::string m_stuffDir;
};

struct Scene::Imp {
  std::unique_ptr<ToonzScene> m_ownScene;  // null: the program's (adopted)
  ToonzScene *m_scene = nullptr;
  bool m_adopted      = false;
  const EngineConfig *m_config = nullptr;  // the engine's
  std::string m_name, m_path, m_projectName, m_outputPath;
  bool m_fileOnly = false;  // SceneOpen::fileOnly: no project, no render
  ~Imp();
};

namespace detail {

void report(Status *status, Code code, const std::string &message);
void log(const EngineConfig &config, LogLevel level,
         const std::string &message);
TFilePath fromUtf8(const char *path);
std::string toUtf8(const TFilePath &path);

// the camera size the camera measures read (tcomposer's
// currentCameraSize)
void setCameraSize(double size);

// TImageStyle::setCurrentScene(), remembering which scene it was given
// (known issue 51)
void setCurrentScene(ToonzScene *scene);
ToonzScene *currentScene();

// the output path as tcomposer chose it without -o, decoded
TFilePath defaultOutputPath(ToonzScene *scene);

// Scene::output() of the scene with these internals
OutputInfo outputOf(const Scene::Imp *imp);

}  // namespace detail
}  // namespace nt
