#pragma once

#ifndef TGCDDISPATCHER_H
#define TGCDDISPATCHER_H

// The main thread dispatcher (tthreadmessage.h) of a program whose main
// thread runs a Cocoa run loop and no Qt event loop: the iPad's (step 19h of
// doc/nexttoonz_core_noqt.md). Posted tasks run on Grand Central Dispatch's
// main queue; a wait on the main thread runs them, and the run loop, until
// it is over. Apple only; it needs no UIKit, so macOS tests it with the same
// code. The shell installs it at start-up, on the main thread:
//
//   TThread::setMainThreadDispatcher(TThread::gcdMainThreadDispatcher());

#ifdef __APPLE__

#include "tcommon.h"
#include "tthreadmessage.h"

#undef DVAPI
#undef DVVAR
#ifdef TNZCORE_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

namespace TThread {

//! The one there is; it lives as long as the program.
DVAPI TMainThreadDispatcher *gcdMainThreadDispatcher();

}  // namespace TThread

#endif  // __APPLE__

#endif  // TGCDDISPATCHER_H
