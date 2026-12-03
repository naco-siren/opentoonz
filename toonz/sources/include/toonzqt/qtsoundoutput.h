#pragma once

#ifndef QTSOUNDOUTPUT_H
#define QTSOUNDOUTPUT_H

#include "tcommon.h"

#undef DVAPI
#undef DVVAR
#ifdef TOONZQT_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//! Installs the desktop's sound output, Qt Multimedia, as the core's
//! (setSoundOutputBackend() in tsound.h; step 13e of
//! doc/nexttoonz_core_noqt.md). Not on Windows, where the core's built-in
//! output (WinMM, tsound_nt.cpp) stays, as before 13e: Qt Multimedia was the
//! output on macOS and Linux only. The application calls it at start;
//! programs that play no sound do not.
#ifndef _WIN32
DVAPI void installQtSoundOutput();
#endif

#endif
