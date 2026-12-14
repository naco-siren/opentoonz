#pragma once

#ifndef DRAWINGDATACORE_INCLUDED
#define DRAWINGDATACORE_INCLUDED

#include "toonz/hook.h"
#include "toonz/txshsimplelevel.h"
#include "tcommon.h"
#include "tfilepath.h"
#include "timage.h"

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class TXsheet;
class TXshChildLevel;

//=============================================================================

//! The frame whose number is d more, the rest the same.
DVAPI TFrameId operator+(const TFrameId &fid, int d);

//! In the cells of the xsheet and of its sub-xsheets (but the childLevels,
//! which it adds to), the level's frames oldFids[i] become newFids[i].
//! Returns whether a cell changed.
DVAPI bool updateLevelFramesInXsheet(TXshSimpleLevel *sl,
                                     const std::vector<TFrameId> &oldFids,
                                     const std::vector<TFrameId> &newFids,
                                     TXsheet *xsh,
                                     std::vector<TXshChildLevel *> &childLevels);

//! Renumbers the level's frames where that is needed to make the ids
//! framesToInsert free. The cells of topXsheet follow when the preference
//! says so. Returns whether a cell changed.
DVAPI bool makeSpaceForFrames(TXshSimpleLevel *sl,
                              const std::set<TFrameId> &framesToInsert,
                              TXsheet *topXsheet);

//! Puts the image in the image cache, under a name that no other image has or
//! had, and returns the name.
DVAPI std::string addToImageCache(const TImageP &img);

//=============================================================================
// DrawingDataCore
// Frames of a level (the images are in the image cache, with the hooks), as
// the commands copy them, keep them for their undo and put them back. The
// images leave the cache with the last copy of the data they were set in;
// without Qt (step 21a of doc/nexttoonz_core_noqt.md). What the application
// puts on the clipboard is a DrawingData (toonz/drawingdata.h), which is one
// of these and asks what there is to ask.
//-----------------------------------------------------------------------------

class DVAPI DrawingDataCore {
public:
  std::map<TFrameId, std::string>
      m_imageSet;  // images are in the cache, the string is the cache id
  HookSet m_levelHooks;
  TXshSimpleLevelP m_level;
  bool m_keepVectorFills = false;

  /*! Define possible level image setting.
  *  \li INSERT Insert images before first selected;
  *  \li OVER_FRAMEID Replace images with the same frameId images in data;
  *  \li OVER_SELECTION Replace selected images with images in data.
  */
  enum ImageSetType { INSERT, OVER_FRAMEID, OVER_SELECTION };

  DrawingDataCore() {}

  DrawingDataCore(const DrawingDataCore *src)
      : m_imageSet(src->m_imageSet)
      , m_level(src->m_level)
      , m_levelHooks(src->m_levelHooks)
      , m_cachedImages(src->m_cachedImages) {}

  // data <- filmstrip
  void setLevelFrames(TXshSimpleLevel *sl, std::set<TFrameId> &frames);

  // The same for frames that are about to be taken out of the level: the
  // images themselves, not copies, and all the level's hooks.
  void takeLevelFrames(TXshSimpleLevel *sl, const std::set<TFrameId> &frames);

  // Whether there is something to put in the level, and it can have it.
  bool canGetLevelFrames(TXshSimpleLevel *sl, const std::set<TFrameId> &frames,
                         ImageSetType setType) const;

  struct Changes {
    bool m_xsheet     = false;  // cells followed the frames moved by INSERT
    bool m_styleAdded = false;  // a palette got styles of the other one
  };

  // data -> filmstrip, when it can (canGetLevelFrames())
  // Se setType == INSERT inserisce i frames nel livello se necessario spostando
  // verso il basso i preesistenti. Altrimenti sostituisce i frames.
  // topXsheet: the one whose cells follow.
  Changes getLevelFrames(TXshSimpleLevel *sl, std::set<TFrameId> &frames,
                         ImageSetType setType, bool cloneImages,
                         bool keepOriginalPalette, TXsheet *topXsheet) const;

  // Return frameId contained in m_imageSet.
  void getFrames(std::set<TFrameId> &frameId) const;
  TXshSimpleLevel *getLevel() const { return m_level.getPointer(); }
  void setKeepVectorFills(bool keep) { m_keepVectorFills = keep; }
  bool getKeepVectorFills() { return m_keepVectorFills; }

protected:
  TImageP getImage(const std::string &imageId, TXshSimpleLevel *sl,
                   const std::map<int, int> &styleTable,
                   bool keepVectorFills = false) const;

private:
  class CachedImages;
  std::shared_ptr<CachedImages> m_cachedImages;
};

#endif  // DRAWINGDATACORE_INCLUDED
