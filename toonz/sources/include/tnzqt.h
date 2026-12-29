#pragma once

#ifndef TNZQT_H
#define TNZQT_H

#include "tcommon.h"

class QPainterPath;
namespace TTextOutlines {
struct Path;
}

#undef DVAPI
#undef DVVAR
#ifdef TNZQT_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//! The library between the core, which has no Qt, and the programs that do
//! (step 20 of doc/nexttoonz_core_noqt.md).
namespace TnzQt {

//! Sets Qt behind every service of the core: the settings files (QSettings),
//! the translations, the main thread's dispatcher (made by TThread::init()),
//! text and the default font, documents and the standard folders, dates,
//! Shift-JIS, the level formats' regular expressions, the order of frame
//! letters and the trash (Linux), the sound device and scrubbing. Without it
//! the core uses its own, which for most of them does nothing.
//!
//! Every program with Qt calls it first in main(), before anything of the
//! core; it needs no application object. Calling it again sets them again.
DVAPI void installServices();

//! Names the organisation and the application for QSettings and
//! QStandardPaths (the cache and local data folders), as the engine did until
//! step 20f: for tcomposer and tcleanup, once they have their application
//! object and before they create the engine. The app names itself.
DVAPI void nameApplication();

//! For command-line tools that create a QApplication (tcomposer, tcleanup):
//! call it before the QApplication is constructed. On macOS it makes AppKit
//! ignore saved window state, so that a previous crash of any program in the
//! app bundle cannot leave the tool waiting on the modal "reopen windows?"
//! alert. Does nothing on other platforms. (TSystem's until step 20g.)
DVAPI void disableWindowStateRestoration();

//! For the same tools, at the same place. On macOS they are programs in the
//! app bundle, and each would have an icon in the Dock while it runs. Does
//! nothing on other platforms.
DVAPI void stayOutOfTheDock();

//! The outline of a letter (ttextoutlines.h), y going down as Qt's does.
DVAPI QPainterPath toQPainterPath(const TTextOutlines::Path &path);

}  // namespace TnzQt

#endif
