#pragma once

#ifndef FFMPEGIO_INCLUDED
#define FFMPEGIO_INCLUDED

#include "tcommon.h"

#undef DVAPI
#ifdef FFMPEGIO_EXPORTS
#define DVAPI DV_EXPORT_API
#else
#define DVAPI DV_IMPORT_API
#endif

//! The movie and audio formats read and written through ffmpeg, a separate
//! program (step 13d of doc/nexttoonz_core_noqt.md): gif, mp4, webm, apng,
//! mov, and webp, 3gp and other movies read only; mp3, ogg, flac, m4a, aac
//! and other audio read only. They are the desktop's (D10: the core starts
//! no processes), so the core's format registries (initImageIo(),
//! initSoundIo()) no longer hold them; a desktop host registers them, after
//! those and after it made the engine. The iPad will register formats of its
//! own (VideoToolbox) the same way.
//!
//! Registers them if ffmpeg is found (ThirdParty::checkFFmpeg(): the path in
//! the preferences; the application looks for it first with
//! ThirdParty::initialize()), and nothing otherwise, as before. Which ones:
//! the movies (what initImageIo() registered) and the audio (what
//! initSoundIo() did), so that each host registers what it registered
//! before: the application and tcomposer both, tconverter and tcleanup only
//! the movies (their engine uses never initialised the sound formats).
enum FfmpegFormats { FfmpegMovies = 1, FfmpegAudio = 2, FfmpegAll = 3 };
DVAPI void initFfmpegIo(int formats = FfmpegAll);

//! Registers the sprite sheet writer ("spritesheet": the frames of a level
//! side by side in a png, and a text file), which draws with QImage and
//! QPainter (step 14d of doc/nexttoonz_core_noqt.md, decision Q14-B). The
//! core's initImageIo() registered it before; every desktop host that calls
//! initImageIo() calls this after it. The iPad has none (known issue 86).
DVAPI void initSpriteSheetIo();

//! Installs the desktop's runner of TExternalProgramFx's program, a process
//! (texternfx.h, step 13f of doc/nexttoonz_core_noqt.md): the core starts no
//! processes of its own. Nothing calls it for now (decision Q13f-C of
//! 2026-12-03, known issue 76): the external program fx starts no program
//! in the application or tcomposer. Kept for the day the fx is mended
//! (arguments, its output back into the tile, only the programs described
//! in plugins/externFxs); its tests install it themselves.
DVAPI void installExternalProgramRunner();

#endif
