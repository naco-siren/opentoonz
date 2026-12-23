#pragma once

#ifndef FRAMESNAPSHOT_H
#define FRAMESNAPSHOT_H

#include "toonz/stagevisitor.h"

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//=============================================================================

class ToonzScene;
class TXsheet;

//! A frame of an xsheet as it is when the object is made, to be drawn later
//! by any thread: what ToonzScene::renderFrame() draws, with no checks (known
//! issue 116; the icons of sub-xsheets are drawn this way).
/*!
  It is made by the thread that edits the scene, which goes through the
  xsheet. Nothing in it belongs to the scene, so that draw() does not read
  what is being edited:

  - vector images are copied, with a copy of their palettes: the cost is that
    of copying the strokes;
  - raster images, full colour or colour mapped, are not copied: they are put
    at once, with the palette and the level's properties they have then, in
    buffers of the size of the frame to draw, as renderFrame() does before
    blending them. The cost is that of \p size, whatever the images' size;
  - meshes are not drawn by renderFrame().

  Images that are not in memory are loaded from their files by the
  constructor, which is slow: ImageManager::isCached() tells.
*/
class DVAPI FrameSnapshot {
  TDimension m_size;
  TAffine m_viewAff;
  Stage::FrameRecord m_record;

public:
  //! \p xsh at \p row (0: the scene's), for a raster of \p size.
  FrameSnapshot(const ToonzScene &scene, const TDimension &size, int row,
                const TXsheet *xsh = 0);

  //! Draws the frame over \p ras, of the size given to the constructor.
  void draw(const TRaster32P &ras) const;
};

#endif  // FRAMESNAPSHOT_H
