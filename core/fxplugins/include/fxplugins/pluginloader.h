#pragma once

#if !defined(TOONZ_PLUGIN_LOADER_H__)
#define TOONZ_PLUGIN_LOADER_H__

#include <string>

#include "tcommon.h"

#undef DVAPI
#undef DVVAR
#ifdef TNZFXPLUGINS_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class TFx;

// Third-party fx plugins for a program (the library tnzfxplugins, step 21f of
// doc/nexttoonz_core_noqt.md). Used on the main thread.
class DVAPI PluginLoader {
public:
  // Loads every *.plugin under <stuff>/plugins, at start-up, and returns when
  // they are loaded. They are opened and initialised on another thread and
  // set up on this one; the program's other work for the main thread goes on
  // in the meantime (TMainThreadDispatcher::waitUntil).
  static void load();

  // An fx of the plugin with this id, "_plg_" in front of it; null when there
  // is none. fxs in files are made through their declarations, as any other.
  static TFx *create_host(const std::string &id);

  // Lets the plugins go: each is closed when its last fx is gone.
  static void clear();
};

#endif
