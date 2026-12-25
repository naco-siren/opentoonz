#pragma once

#include "engine/ntexport.h"
#include "engine/ntstatus.h"

namespace nt {

// What a cleanup reports, as it goes (step 11.2b of
// doc/nexttoonz_core_noqt.md, decision Q11.2-A).
enum class CleanupEvent : int {
  // a level is about to be cleaned up: level, path, codedPath, target
  level = 0,
  // one of its frames is about to be: frameId
  frame = 1,
  // that frame was cleaned up before and is left as it is
  skipped = 2,
  // that frame could not be read: text
  missing = 3,
  // a line of information, as tcleanup printed it: text (the settings
  // file's tif, the default cleanup palette not found, ...)
  note = 4,
  // a line about something that failed and did not stop the cleanup: text
  error = 5,
  // the level is written: files lists what was written for it
  levelDone = 6,
};

struct CleanupReport {
  CleanupEvent event = CleanupEvent::note;
  // All UTF-8, valid during the call, never null.
  const char *level     = "";  // the level's name
  const char *path      = "";  // where its cleaned frames go (decoded)
  const char *codedPath = "";  // the same as the scene keeps it (+drawings/...)
  const char *target    = "";  // the target path as the scene keeps it
  const char *frameId   = "";  // as the file names write it ("0001")
  const char *text      = "";
  // levelDone: the files written for the level (the level, its palette,
  // the copies without paint), absolute, one per line
  const char *files = "";
};

typedef void (*CleanupFunction)(void *context, const CleanupReport &report);

// A cleanup, as tcleanup did it (step 11.2b): the scanned and full raster
// levels of a scene (Scene::newCleanupJob()), or the tif beside a cleanup
// settings file (Engine::newCleanupJob()), cleaned up into Toonz raster
// levels with the scene's cleanup settings, or the .cln beside each level.
// It writes the levels; saving the scene is the caller's (Scene::save()).
// It runs on the calling thread and does not use the thread pool. Deleted
// by the caller, before its scene and the engine.
class NT_ENGINE_API CleanupJob final {
public:
  ~CleanupJob();

  CleanupJob(const CleanupJob &)            = delete;
  CleanupJob &operator=(const CleanupJob &) = delete;

  // tcleanup's -onlyvisible: leave out the columns whose preview is off
  void setOnlyVisible(bool on) noexcept;
  // -overwriteAll: clean up again the frames cleaned up before
  void setOverwriteAll(bool on) noexcept;
  // -overwriteNoPaint: when the "save the unpainted level" preference is
  // on and a level was cleaned up before, write the cleanup into nopaint/
  void setOverwriteNoPaint(bool on) noexcept;
  void setReportCallback(CleanupFunction function, void *context) noexcept;

  // The project the scene or the settings file belongs to.
  const char *projectName() const noexcept;

  // Cleans up. ok when it went to the end (frames that could not be read
  // are reported, and skipped); environment when a nopaint folder cannot be
  // made; badInput when the settings file's level cannot be loaded (the
  // message is tcleanup's line); internal for an exception. Once per job.
  Status run() noexcept;

  // Whether it gave up and said ok: never since known issue 67 was fixed
  // (it gave up so when the nopaint folder, made from the coded path,
  // could not be made). Kept for the callers.
  bool stopped() const noexcept;
  int levelsDone() const noexcept;

  struct Imp;

private:
  friend class Engine;
  friend class Scene;
  Imp *m_imp;

  explicit CleanupJob(Imp *imp) noexcept;
};

}  // namespace nt
