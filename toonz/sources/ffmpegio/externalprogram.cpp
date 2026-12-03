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

bool runExternalProgram(const std::string &executablePath,
                        const std::string &args) {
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
  // The executable and the arguments (which start with a space), through
  // the shell. Before 13f the arguments were never passed here: the command
  // line was the executable and an uninitialised buffer (known issue 76).
  std::string cmdline = executablePath + args;
  return std::system(cmdline.c_str()) != -1;
#endif
}

}  // namespace

void installExternalProgramRunner() {
  setExternalProgramRunner(&runExternalProgram);
}
