#pragma once

#ifndef SHELLMOVIE_H
#define SHELLMOVIE_H

// Movies written by the system itself (AVFoundation), so that nobody needs
// ffmpeg (section 10 of doc/nexttoonz_native_shell_tools.md). On macOS and
// iPadOS only.

#include "tcommon.h"

#undef DVAPI
#ifdef TNZSHELL_EXPORTS
#define DVAPI DV_EXPORT_API
#else
#define DVAPI DV_IMPORT_API
#endif

//! Makes "mp4" (H.264 and AAC, opaque) and "mov" (ProRes 4444 with its
//! transparency, and the sound as it is) formats that levels, and so renders,
//! are written in: TLevelWriterP, nt::RenderJob. A host calls it once, after
//! the engine is there, and does not register ffmpeg's as well.
//!
//! A frame is saved after the one before it, on any thread, and is on the
//! screen for as long as the frame rate says, whatever its number. What cannot
//! be written throws a TImageException in save(). The movie is complete when
//! the writer is gone; when its end could not be written there is no file.
//! What had been in its place is deleted at the first frame: a host that wants
//! to keep it until the render is over gives another name, and renames.
DVAPI void initMovieIo();

#endif
