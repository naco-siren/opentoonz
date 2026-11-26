#pragma once

#include "engine/ntengine.h"
#include "engine/ntscene.h"
#include "engine/ntstatus.h"

#include <string>
#include <vector>

// What engine_test_main.cpp sets up for the tests of this program.
namespace engine_test {

nt::Engine *engine();          // the process's engine
std::string scratch();         // the scratch folder of this process
std::string project();         // its copy of the reference project
std::vector<std::string> &log();  // "<level> <message>", in order

}  // namespace engine_test
