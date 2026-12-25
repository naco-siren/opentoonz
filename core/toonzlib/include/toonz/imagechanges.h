#pragma once

#ifndef IMAGECHANGES_H
#define IMAGECHANGES_H

// Tells who keeps copies of the images of levels and xsheets that one has
// changed (step 17.1d of doc/nexttoonz_core_noqt.md, decision Q17.1-E): the
// interface's OpenGL library drops the textures it made of them (Plastic's,
// textureutils.cpp in toonzglview). toonzlib called texture_utils itself
// until then; the calls are the same, in the same places.
//
// Threads: a notification is given on the thread that changes the image,
// at once, as the calls were; listeners act on that thread before it
// returns (the texture storage is locked, as it was).

#include "tcommon.h"

class TXsheet;
class TXshSimpleLevel;
class TFrameId;

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

namespace ImageChanges {

class DVAPI Listener {
public:
  virtual ~Listener() {}
  //! A frame of a level changed (or is going).
  virtual void onLevelFrameChanged(const TXshSimpleLevel *level,
                                   const TFrameId &fid) = 0;
  //! Any frame of an xsheet may have changed (or the xsheet is going).
  virtual void onXsheetChanged(const TXsheet *xsheet) = 0;
};

//! At start-up; a listener stays until removed.
DVAPI void addListener(Listener *listener);
DVAPI void removeListener(Listener *listener);

DVAPI void levelFrameChanged(const TXshSimpleLevel *level,
                             const TFrameId &fid);
DVAPI void xsheetChanged(const TXsheet *xsheet);

}  // namespace ImageChanges

#endif
