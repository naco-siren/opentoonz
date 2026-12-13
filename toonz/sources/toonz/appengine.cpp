#include "appengine.h"

#include "engine/ntengine.h"
#include "engine/ntstatus.h"

#include "texception.h"

nt::Engine *appEngine() {
  static nt::Engine *engine = nullptr;
  if (!engine) {
    nt::EngineConfig config;
    config.setup = nt::EngineSetup::byProgram;
    nt::Status status;
    engine = nt::Engine::create(config, &status);
    if (!engine) throw TException(status.message());
  }
  return engine;
}
