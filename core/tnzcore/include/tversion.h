#pragma once

#ifndef TVER_INCLUDED
#define TVER_INCLUDED

namespace TVER {

class ToonzVersion {
public:
  std::string getAppName(void);
  std::string getFileWriterName(void);
  float getAppVersion(void);
  float getAppRevision(void);
  std::string getAppNote(void);
  std::string getSystemVarPrefix(void);
  bool hasAppNote(void);
  std::string getAppVersionString(void);
  std::string getAppRevisionString(void);
  std::string getAppVersionInfo(std::string msg);

private:
  // The product's name: window titles, the Qt application name and with it
  // where the user's data is kept (doc/nexttoonz_plan.md, the rename).
  const char *applicationName = "NextToonz";
  // The name written into the files the app saves (a scene's <generator>, the
  // creator of a .pli or .tlv): still OpenToonz, so that what it saves stays
  // byte for byte what it saved before the rename, and what the official
  // release saves (decision of 2026-12-25, question 9).
  const char *fileWriterName      = "OpenToonz";
  const float applicationVersion  = 1.8f;
  const float applicationRevision = 0;
  const char *applicationNote     = "";
  const char *systemVarPrefix     = "TOONZ";
};

inline std::string ToonzVersion::getAppName(void) {
  std::string appname = applicationName;
  return appname;
}
inline std::string ToonzVersion::getFileWriterName(void) {
  return fileWriterName;
}
inline float ToonzVersion::getAppVersion(void) {
  float appver = applicationVersion;
  return appver;
}
inline float ToonzVersion::getAppRevision(void) {
  float apprev = applicationRevision;
  return apprev;
}
inline std::string ToonzVersion::getAppNote(void) {
  std::string appnote = applicationNote;
  return appnote;
}
inline std::string ToonzVersion::getSystemVarPrefix(void) {
  std::string prefix = systemVarPrefix;
  return prefix;
}
inline bool ToonzVersion::hasAppNote(void) { return *applicationNote != 0; }
inline std::string ToonzVersion::getAppVersionString(void) {
  char buffer[50];
  snprintf(buffer, sizeof(buffer), "%.1f", applicationVersion);
  std::string appver = std::string(buffer);
  return appver;
}
inline std::string ToonzVersion::getAppRevisionString(void) {
  char buffer[50];
  snprintf(buffer, sizeof(buffer), "%g", applicationRevision);
  std::string apprev = std::string(buffer);
  return apprev;
}
inline std::string ToonzVersion::getAppVersionInfo(std::string msg) {
  std::string appinfo = std::string(applicationName);
  appinfo += " " + msg + " v";
  appinfo += getAppVersionString();
  appinfo += "." + getAppRevisionString();
  if (hasAppNote()) appinfo += " " + std::string(applicationNote);
  return appinfo;
}

}  // namespace TVER

#endif  // TVER_INCLUDED
