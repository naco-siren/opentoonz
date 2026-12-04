#pragma once

#ifndef TOONZQT_COREFEEDBACK_INCLUDED
#define TOONZQT_COREFEEDBACK_INCLUDED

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

//! Shows the core's busy and progress feedback (tmessage.h) as the core
//! showed it itself until step 17c of doc/nexttoonz_core_noqt.md: Qt's wait
//! override cursor and a modal QProgressDialog. The application calls it once
//! at start-up, on the main thread.
DVAPI void installCoreFeedbackSinks();

#endif
