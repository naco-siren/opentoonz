#pragma once

#ifndef TCACHERESOURCEPOOL_INCLUDED
#define TCACHERESOURCEPOOL_INCLUDED

#include "tcommon.h"
#include "tfilepath.h"

#include "tcacheresource.h"

#include <string>

#include "tthreadmessage.h"

#undef DVAPI
#undef DVVAR
#ifdef TFX_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//============================================================================

class THDCacheResourcePool;
class TCacheResource;
class TFilePath;

//============================================================================

class DVAPI TCacheResourcePool final {

  THDCacheResourcePool *m_hdPool;
  TFilePath m_path;

  typedef std::map<std::string, TCacheResource *> MemResources;
  MemResources m_memResources;
  TThread::Mutex m_memMutex;

  unsigned int m_searchCount;
  bool m_foundIterator;
  MemResources::iterator m_searchIterator;

  TCacheResourcePool();
  ~TCacheResourcePool();

public:
  // General functions

  static TCacheResourcePool *instance();

  // Standard strings since step 10g of doc/nexttoonz_core_noqt.md: the only
  // callers outside the pool are in code built with USE_SQLITE_HDPOOL, never
  // defined (several of these are not even defined).
  void setPath(const std::wstring &cacheRoot, const std::wstring &projectName,
               const std::wstring &sceneName);
  const TFilePath &getPath() const;
  void reset();

  void beginCachedSearch();
  void endCachedSearch();

public:
  // Pool management functions

  void flushResources();

  unsigned int getCurrentSize() const;
  unsigned int getSizeAccessedAfterDays(int days) const;

  void clear();
  void clear(const std::wstring &cacheRoot, const std::wstring &projectName,
             const std::wstring &sceneName);

  void clearKeyword(const std::string &keyword);

  void addReference(TCacheResourceP resource, const std::string &flag);
  void releaseReference(TCacheResourceP resource, const std::string &flag);
  void releaseReferences(const std::string &flag);

  void clearFxResources(std::wstring fxId);

  void clearAccessedUpToSize(int MB);
  void clearAccessedAfterDays(int days);
  void clearAccessedAfterSessions(int sessionsCount);

  // Automatic management functions

  void setMaximumSize(int MB);
  int getMaximumSize() const;

  void setResourcesAccessTimeOut(int days);
  int getResourcesAccessTimeOut() const;

  // void setAutomaticCleanupInterval(int days, int minutes);

private:
  // Resources interaction functions

  friend class TCacheResource;
  friend class TCacheResourceP;

  // The resource comes with a reference, which is the caller's.
  TCacheResource *getResource(const std::string &name, bool createIfNone);
  // Gives a reference back, and deletes the resource if it was the last one.
  void releaseResource(TCacheResource *resource);

  void invalidateAll();

private:
  // HD Pool functions

  bool isHDActive();
  void startBacking(TCacheResource *resource);
  void saveResourceInfos(TCacheResource *resource);
  void touchBackingPath(TCacheResource *resource);
  std::wstring getPoolRoot(const std::wstring &cacheRoot,
                           const std::wstring &projectName,
                           const std::wstring &sceneName);
  void clearResource(const std::wstring &path);
};

#endif  // TCACHERESOURCEPOOL_INCLUDED
