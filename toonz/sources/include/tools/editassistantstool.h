#pragma once

#ifndef EDITASSISTANTSTOOL_H
#define EDITASSISTANTSTOOL_H

#include "tcommon.h"

#undef DVAPI
#ifdef TNZTOOLS_EXPORTS
#define DVAPI DV_EXPORT_API
#else
#define DVAPI DV_IMPORT_API
#endif

//! The "Auto-Switch & Keep" option of the Edit Assistants tool, kept with the
//! program's settings.
DVAPI bool isEditAssistantsAutoSwitchAndKeepEnabled();

#endif
