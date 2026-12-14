// Where an application would look for its files, asked of its own tnzcore
// before the application is started. Put beside the program in the copied
// bundle (apps.py); prints one path a line. Not part of hands.m, which knows
// nothing of the application.
//   nt_paths <program> <stuff folder>
#include <cstdio>
#include <string>

class TFilePath {  // its only member, in every version compared
public:
  std::wstring m_path;
};
namespace TEnv {
void setApplicationFileName(std::string);
void setRootVarName(std::string);
void setSystemVarPrefix(std::string);
bool setArgPathValue(std::string, std::string);
TFilePath getSystemVarPathValue(std::string);
TFilePath getStuffDir();
TFilePath getConfigDir();
}  // namespace TEnv

static void say(const char *name, const TFilePath &path) { printf("%s=%ls\n", name, path.m_path.c_str()); }

int main(int, char **argv) {
  TEnv::setApplicationFileName(argv[1]);
  TEnv::setRootVarName("TOONZROOT");
  TEnv::setSystemVarPrefix("TOONZ");
  TEnv::setArgPathValue("TOONZROOT", argv[2]);
  say("STUFF", TEnv::getStuffDir());
  say("CONFIG", TEnv::getConfigDir());
  for (const char *name : {"PROFILES", "CACHEROOT", "PROJECTS", "LIBRARY", "FXPRESETS", "STUDIOPALETTE"})
    say(name, TEnv::getSystemVarPathValue(std::string("TOONZ") + name));
}
