// The desktop's runner of TExternalProgramFx's program (texternfx.h, step 13f
// of doc/nexttoonz_core_noqt.md): what TExternalProgramFx::doCompute did
// itself before 13f. The application and tcomposer install it.

#include "ffmpegio.h"

#include "texternfx.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <cstdlib>
#endif

#include <string>

namespace {

// Whether the program gets its arguments on macOS and Linux. Not for now
// (decision Q13f-B of 2026-12-02): before step 13f the command line there
// was the executable and an uninitialised buffer, so the arguments never
// reached the program (known issue 76); passing them would let a scene drive
// an external program with arguments, which the owner decides. To pass them,
// switch this to true (and enable the DISABLED_ test in
// tests/unit/toonzlib/test_externfx_runner.cpp). Windows has always passed them.
constexpr bool kPassArgumentsOnUnix = false;

bool runExternalProgram(const std::string &executablePath,
                        const std::string &args) {
  // an fx with no program (an unknown fx type without a description in
  // plugins/externFxs) runs nothing
  if (executablePath.empty()) return false;
#ifdef _WIN32
  // As before 13f (edited blind: only moved here, with the handles of a
  // process that did not start no longer waited on)
  char buffer[1024];
  ExpandEnvironmentStrings(args.c_str(), buffer, 1024);

  STARTUPINFO si;
  PROCESS_INFORMATION pinfo;

  GetStartupInfo(&si);

  BOOL ret = CreateProcess(
      (char *)executablePath.c_str(),           // name of executable module
      buffer,                                   // command line string
      NULL,                                     // SD
      NULL,                                     // SD
      TRUE,                                     // handle inheritance option
      CREATE_NO_WINDOW, /*CREATE_NEW_CONSOLE*/  // creation flags
      NULL,                                     // new environment block
      NULL,                                     // current directory name
      &si,                                      // startup information
      &pinfo                                    // process information
  );
  if (!ret) return false;

  // wait until the process ends
  WaitForSingleObject(pinfo.hProcess, INFINITE);

  DWORD exitCode;
  GetExitCodeProcess(pinfo.hProcess,  // handle to the process
                     &exitCode);      // termination status
  return true;
#else
  // Through the shell, as before 13f; the arguments (which start with a
  // space) only when kPassArgumentsOnUnix is true.
  std::string cmdline =
      kPassArgumentsOnUnix ? executablePath + args : executablePath;
  return std::system(cmdline.c_str()) != -1;
#endif
}

}  // namespace

void installExternalProgramRunner() {
  setExternalProgramRunner(&runExternalProgram);
}
