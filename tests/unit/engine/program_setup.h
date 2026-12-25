#pragma once

// nexttoonz_engine_program_tests: what its main() set up itself before it
// made the engine (EngineSetup::byProgram), as the application's does, and
// what create() said at the points where something was still missing.

#include "engine/ntengine.h"
#include "engine/ntstatus.h"

#include "tfilepath.h"

#include <string>

class TMeasure;

namespace engine_test {

struct ProgramSetup {
  nt::Status beforeAnything, beforeThreads;
  nt::Status withAHook, withPaths, forLevels;

  // marks: a second setup would change each
  int threadInits  = 0;  // calls of TThread::init() after main()'s
  TMeasure *zdepth = nullptr;
  TFilePath brushes;
};

const ProgramSetup &programSetup();

// Null, and *status says why, as Engine::create(). log: the engine's.
nt::Engine *setUpAsTheApplication(const char *program,
                                  const std::string &stuff,
                                  nt::LogFunction log, nt::Status *status);

// Deletes the engine. False, and a message on stderr, when that took the
// program's image cache with it.
bool deleteTheProgramsEngine(nt::Engine *engine);

}  // namespace engine_test
