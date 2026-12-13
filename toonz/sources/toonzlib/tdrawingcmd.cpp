#include "toonz/tdrawingcmd.h"

// TnzLib includes
#include "toonz/drawingdatacore.h"
#include "toonz/hook.h"
#include "toonz/levelset.h"
#include "toonz/preferences.h"
#include "toonz/sceneproperties.h"
#include "toonz/tcellcmd.h"
#include "toonz/tcolumnhandlecore.h"
#include "toonz/tframehandlecore.h"
#include "toonz/tobjecthandlecore.h"
#include "toonz/toonzscene.h"
#include "toonz/tpalettehandlecore.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/txshcell.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txshcolumn.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshlevelhandlecore.h"
#include "toonz/txshleveltypes.h"

// TnzCore includes
#include "historytypes.h"
#include "timagecache.h"
#include "tmessage.h"
#include "ttranslatabletext.h"
#include "tundo.h"

#include <algorithm>
#include <memory>

namespace {

TXsheet *topXsheet(const TXsheetCmdContext &ctx) {
  return ctx.scene->getScene()->getTopXsheet();
}

void iconsChanged(TXshSimpleLevel *sl, const std::set<TFrameId> &frames,
                  bool removed, const TXsheetCmdContext &ctx) {
  if (ctx.iconsChanged) ctx.iconsChanged(sl, frames, removed);
}

void drawingChanged(TXshSimpleLevel *sl, const TFrameId &fid,
                    const TXsheetCmdContext &ctx) {
  if (ctx.drawingChanged) ctx.drawingChanged(sl, fid);
}

//-----------------------------------------------------------------------------

TFrameId getNewFrameId(TXshSimpleLevel *sl, int row) {
  TFrameId fid(row + 1);
  if (sl->isFid(fid)) {
    char letter = 'a';
    fid         = TFrameId(fid.getNumber(), letter);
    while (letter < 'z' && sl->isFid(fid))
      fid = TFrameId(fid.getNumber(), ++letter);
  }
  return fid;
}

//-----------------------------------------------------------------------------

TFrameId getDesiredFId(TXshCellColumn *column, int r0, TXshSimpleLevel *sl,
                       int row, TFrameId &maxFId) {
  // search upper cells in the current column and return the next fids to be
  // inserted if the maximum fid has no suffix it returns next number, otherwise
  // returns next suffix.
  maxFId = TFrameId(0);
  // in case inserting a new frame on the top
  if (row <= r0) return TFrameId(1);
  TFrameId neighborFId;
  for (int r = row - 1; r >= r0; r--) {
    if (sl != column->getCell(r).getSimpleLevel()) continue;
    TFrameId tmpFId = column->getCell(r).getFrameId();
    if (neighborFId.isEmptyFrame()) neighborFId = tmpFId;
    if (maxFId < tmpFId) maxFId = tmpFId;
  }

  const std::wstring suffix = maxFId.getLetterW();
  // increment letter
  if (suffix.size() == 1 && ((suffix[0] >= L'A' && suffix[0] < L'Z') ||
                             (suffix[0] >= L'a' && suffix[0] < L'z')) &&
      maxFId == neighborFId)
    return TFrameId(maxFId.getNumber(), char(suffix[0] + 1));
  else
    return TFrameId(maxFId.getNumber() + 1);
}

//-----------------------------------------------------------------------------

// The frame whose drawing must move on so that fid, the frames above maxFid
// and at fid's place, is free.
TFrameId nextFrameId(const TFrameId &frame, bool byLetter) {
  if (!byLetter) return TFrameId(frame.getNumber() + 1, frame.getLetterW());
  std::wstring letter = frame.getLetterW();
  if (letter.empty()) return TFrameId(frame.getNumber(), 'a');
  if (letter == L"z" || letter == L"Z") return TFrameId(frame.getNumber() + 1);
  letter.back()++;  // the last letter
  return TFrameId(frame.getNumber(), letter);
}

// Renumbers the level's frames, and the cells, where that is needed to make
// fid free: the ones after maxFid, as far as they follow one another. Returns
// whether it did.
bool renumberForInsertFId(TXshSimpleLevel *sl, const TFrameId &fid,
                          const TFrameId &maxFid, TXsheet *xsh) {
  std::vector<TFrameId> oldFrames;
  sl->getFids(oldFrames);
  std::vector<TFrameId> fids = oldFrames;
  if (std::find(fids.begin(), fids.end(), fid) == fids.end()) return false;

  const bool byLetter = !fid.getLetterW().empty();
  const std::set<TFrameId> fidsSet(fids.begin(), fids.end());
  std::vector<TFrameId> toBeShifted;
  TFrameId last = fid;
  for (auto it = fidsSet.upper_bound(maxFid); it != fidsSet.end(); ++it) {
    if (*it > last) break;
    toBeShifted.push_back(*it);
    last = nextFrameId(*it, byLetter);
  }
  if (toBeShifted.empty()) return false;

  for (TFrameId &frame : fids)
    if (std::find(toBeShifted.begin(), toBeShifted.end(), frame) !=
        toBeShifted.end())
      frame = nextFrameId(frame, byLetter);

  std::vector<TXshChildLevel *> childLevels;
  updateLevelFramesInXsheet(sl, oldFrames, fids, xsh, childLevels);
  sl->renumber(fids);
  return true;
}

}  // namespace

//=============================================================================
//  TDrawingCreationRecord
//-----------------------------------------------------------------------------

TDrawingCreationRecord::TDrawingCreationRecord(TXshSimpleLevel *level,
                                               const TFrameId &frameId,
                                               const TDrawingCreation &creation,
                                               const TPaletteP &oldPalette,
                                               const TXsheetCmdContext &ctx)
    : m_level(level)
    , m_frameId(frameId)
    , m_row(-1)
    , m_col(-2)
    , m_isEditingLevel(ctx.frame->isEditingLevel())
    , m_creation(creation)
    , m_oldPalette(oldPalette) {
  if (!m_isEditingLevel) {
    m_col = ctx.column->getColumnIndex();
    m_row = ctx.frame->getFrameIndex();
  } else
    m_creation.cells.clear();
  if (!m_creation.levelRenumbered) {
    m_creation.oldFids.clear();
    m_creation.newFids.clear();
  }
  if (m_creation.frameCreated) {
    static int idCount = 0;
    m_imageId          = "TToolUndo" + std::to_string(idCount++);
    TImageCache::instance()->add(m_imageId, level->getFrame(frameId, false),
                                 false);
  }
}

//-----------------------------------------------------------------------------

TDrawingCreationRecord::~TDrawingCreationRecord() {
  TImageCache::instance()->remove(m_imageId);
}

//-----------------------------------------------------------------------------

void TDrawingCreationRecord::insertLevelAndFrame(
    const TXsheetCmdContext &ctx) const {
  if (m_creation.levelRenumbered) {
    std::vector<TXshChildLevel *> childLevels;
    updateLevelFramesInXsheet(m_level.getPointer(), m_creation.oldFids,
                              m_creation.newFids, topXsheet(ctx), childLevels);
    m_level->renumber(m_creation.newFids);
    ctx.xsheet->notifyXsheetChanged();
  }
  if (m_creation.levelCreated) {
    TLevelSet *levelSet = ctx.scene->getScene()->getLevelSet();
    if (levelSet) {
      levelSet->insertLevel(m_level.getPointer());
      ctx.scene->notifyCastChange();
    }
  }
  if (m_creation.frameCreated) {
    TXsheet *xsh = ctx.xsheet->getXsheet();
    TImageP img  = TImageCache::instance()->get(m_imageId, false);
    m_level->setFrame(m_frameId, img);
    if (!m_isEditingLevel) {
      for (const TDrawingCreation::CellOps &ops : m_creation.cells) {
        TXshCell cell;
        if (ops.type == TDrawingCreation::CellOps::BlankToExisting)
          cell = xsh->getCell(ops.r0 - 1, m_col);
        else
          cell = TXshCell(m_level.getPointer(), m_frameId);
        for (int r = ops.r0; r <= ops.r1; r++) xsh->setCell(r, m_col, cell);
      }
    }
    ctx.level->notifyLevelChange();
  }
}

//-----------------------------------------------------------------------------

void TDrawingCreationRecord::removeLevelAndFrame(
    const TXsheetCmdContext &ctx) const {
  if (m_creation.frameCreated) {
    m_level->eraseFrame(m_frameId);
    if (!m_isEditingLevel) {
      TXsheet *xsh = ctx.xsheet->getXsheet();
      TXshCell cell;
      for (const TDrawingCreation::CellOps &ops : m_creation.cells) {
        if (ops.type == TDrawingCreation::CellOps::ExistingToNew)
          cell = xsh->getCell(ops.r0 - 1, m_col);
        for (int r = ops.r0; r <= ops.r1; r++) xsh->setCell(r, m_col, cell);
      }
      if (m_creation.cells.empty()) xsh->setCell(m_row, m_col, cell);
    }
    if (m_creation.levelCreated) {
      TLevelSet *levelSet = ctx.scene->getScene()->getLevelSet();
      if (levelSet) {
        levelSet->removeLevel(m_level.getPointer());
        ctx.scene->notifyCastChange();
      }
    }
  }
  if (m_oldPalette.getPointer()) {
    m_level->getPalette()->assign(TPaletteP(m_oldPalette->clone()).getPointer());
    ctx.levelPalette->notifyPaletteChanged();
  }
  if (m_creation.levelRenumbered) {
    std::vector<TXshChildLevel *> childLevels;
    updateLevelFramesInXsheet(m_level.getPointer(), m_creation.newFids,
                              m_creation.oldFids, topXsheet(ctx), childLevels);
    m_level->renumber(m_creation.oldFids);
    ctx.xsheet->notifyXsheetChanged();
  }
  if (m_creation.frameCreated || m_creation.levelCreated)
    ctx.level->notifyLevelChange();
}

//=============================================================================
//  touchDrawing
//-----------------------------------------------------------------------------

TDrawingCmd::TouchOptions TDrawingCmd::TouchOptions::fromPreferences(
    const std::vector<int> &levelTypes) {
  Preferences *pref = Preferences::instance();
  TouchOptions options;
  options.levelTypes    = levelTypes;
  options.autoCreate    = pref->isAutoCreateEnabled();
  options.createInHolds = pref->isCreationInHoldCellsEnabled();
  return options;
}

//-----------------------------------------------------------------------------

TImage *TDrawingCmd::touchFrame(TXshSimpleLevel *sl, TFrameId fid,
                                bool autoCreate, TDrawingCreation &creation,
                                const TXsheetCmdContext &ctx) {
  creation = TDrawingCreation();
  if (!sl || sl->isEmpty()) return nullptr;

  TImageP img = sl->getFrame(fid, true);
  if (!img) {
    // no drawing found
    if (sl->isSubsequence() || sl->isReadOnly() || !autoCreate) return nullptr;

    // create a new drawing
    img = sl->createEmptyFrame();
    // modify frameId to be with the same frame format as existing frames
    sl->formatFId(fid, ctx.scene->getScene()
                           ->getProperties()
                           ->formatTemplateFIdForInput());
    sl->setFrame(fid, img);
    ctx.level->notifyLevelChange();
    creation.frameCreated = true;
  }
  return img.getPointer();
}

//-----------------------------------------------------------------------------

TImage *TDrawingCmd::touchDrawing(int row, int col, const TouchOptions &options,
                                  TDrawingCreation &creation,
                                  const TXsheetCmdContext &ctx) {
  typedef TDrawingCreation::CellOps CellOps;
  creation = TDrawingCreation();

  Preferences *pref           = Preferences::instance();
  const bool animationSheet   = pref->isAnimationSheetEnabled();
  const bool autoStretch      = pref->isAutoStretchEnabled();
  const bool autoRenumber     = pref->isAutorenumberEnabled();

  if (col < 0) return nullptr;
  ToonzScene *scene = ctx.scene->getScene();
  TXsheet *xsh      = ctx.xsheet->getXsheet();
  if (!xsh) return nullptr;
  const TFrameId tmplFId = scene->getProperties()->formatTemplateFIdForInput();

  // Creates the drawing in the level; the frame's number has the format of
  // the existing ones.
  TImageP img;
  auto createFrame = [&](TXshSimpleLevel *sl, TFrameId fid) {
    img                   = sl->createEmptyFrame();
    creation.frameCreated = true;
    sl->formatFId(fid, tmplFId);
    sl->setFrame(fid, img);
    return TXshCell(sl, fid);
  };
  auto renumber = [&](TXshSimpleLevel *sl, const TFrameId &fid,
                      const TFrameId &maxFid) {
    sl->getFids(creation.oldFids);
    creation.levelRenumbered =
        renumberForInsertFId(sl, fid, maxFid, scene->getTopXsheet());
    if (creation.levelRenumbered) sl->getFids(creation.newFids);
  };
  auto notify = [&]() {
    ctx.xsheet->notifyXsheetChanged();
    ctx.scene->notifyCastChange();
    ctx.level->notifyLevelChange();
  };

  TXshCell cell       = xsh->getCell(row, col);
  TXshSimpleLevel *sl = cell.getSimpleLevel();

  if (sl) {
    // current cell is not empty
    if (options.createInHolds && row > 0 &&
        xsh->getCell(row - 1, col) == xsh->getCell(row, col)) {
      // CreateInHoldCells is enabled and the current cell is a "hold".
      // We must create a new drawing.
      // measure the hold length (starting from the current row) : r0-r1
      int r0 = row, r1 = row;
      if (autoStretch)
        while (xsh->getCell(r1 + 1, col) == cell) r1++;
      // find the proper frameid (possibly adding a suffix, in order to avoid a
      // fid already used)
      TFrameId fid;
      TXshCellColumn *column = xsh->getColumn(col)->getCellColumn();
      if (autoRenumber && column) {
        TFrameId maxFid;
        if (animationSheet) {
          fid    = TFrameId(row + 1);
          maxFid = TFrameId(row);
        } else {
          int r_begin, r_end;
          column->getRange(r_begin, r_end);
          fid = getDesiredFId(column, r_begin, sl, row, maxFid);
        }
        renumber(sl, fid, maxFid);
      } else
        fid = animationSheet ? getNewFrameId(sl, row)
                             : sl->index2fid(sl->getFrameCount());
      cell = createFrame(sl, fid);
      // update the xsheet (change the current cell and possibly all the
      // following "hold")
      for (int r = r0; r <= r1; r++) xsh->setCell(r, col, cell);
      notify();
      creation.cells.push_back({r0, r1, CellOps::ExistingToNew});
    }
    // if the level does not contain a frame in the current cell
    // (i.e. drawing on the cell with red numbers)
    else if (!sl->isFid(cell.getFrameId())) {
      // no drawing found
      if (sl->isSubsequence() || sl->isReadOnly() || !options.autoCreate)
        return nullptr;
      // create a new drawing
      img = sl->createEmptyFrame();
      sl->setFrame(cell.getFrameId(), img);
      ctx.xsheet->notifyXsheetChanged();
      ctx.level->notifyLevelChange();
      creation.frameCreated = true;
      return img.getPointer();
    }

    // we've found the image. return it.
    return cell.getImage(true).getPointer();
  }

  // current cell is empty.
  if (!options.autoCreate) return nullptr;

  // get the column range
  int r0, r1;
  xsh->getCellRange(col, r0, r1);
  // in case the column is not empty
  if (r0 <= r1) {
    // We must create a new drawing in the column level and possibly add "holds"

    // find the last not-empty cell before the current one (a) and the first
    // after (b)
    int a = row - 1, b = row + 1;
    while (a >= r0 && xsh->getCell(a, col).isEmpty()) a--;
    while (b <= r1 && xsh->getCell(b, col).isEmpty()) b++;

    // find the level we must attach to
    if (a >= r0) {
      // there is a not-empty cell before the current one
      sl = xsh->getCell(a, col).getSimpleLevel();
    } else if (b <= r1) {
      sl = xsh->getCell(b, col).getSimpleLevel();
    }
    if (sl && !sl->isSubsequence() && !sl->isReadOnly()) {
      // note: sl should be always !=0 (the column is not empty)
      // if - for some reason - it is == 0 or it is not editable,
      // then we skip to empty-column behaviour

      // find the proper frameid
      TFrameId fid;
      TXshCellColumn *column = xsh->getColumn(col)->getCellColumn();
      if (autoRenumber && column) {
        TFrameId maxFid(row);
        fid = animationSheet ? TFrameId(row + 1)
                             : getDesiredFId(column, r0, sl, row, maxFid);
        renumber(sl, fid, maxFid);
      } else
        fid = animationSheet ? getNewFrameId(sl, row)
                             : sl->index2fid(sl->getFrameCount());
      cell = createFrame(sl, fid);
      xsh->setCell(row, col, cell);

      // create holds
      if (!autoStretch) {
        creation.cells.push_back({row, row, CellOps::BlankToNew});
      } else if (a >= r0) {
        // create a hold before : [a+1, row-1]
        TXshCell aCell = xsh->getCell(a, col);
        for (int i = a + 1; i < row; i++) xsh->setCell(i, col, aCell);
        creation.cells.push_back({a + 1, row - 1, CellOps::BlankToExisting});

        if (b <= r1 && xsh->getCell(b, col).getSimpleLevel() == sl) {
          // create also a hold after
          for (int i = row + 1; i < b; i++) xsh->setCell(i, col, cell);
          creation.cells.push_back({row, b - 1, CellOps::BlankToNew});
        } else {
          creation.cells.push_back({row, row, CellOps::BlankToNew});
        }
      } else if (b <= r1) {
        // create a hold after
        for (int i = row + 1; i < b; i++) xsh->setCell(i, col, cell);
        creation.cells.push_back({row, b - 1, CellOps::BlankToNew});
      }
      notify();
      return cell.getImage(true).getPointer();
    }
  }

  // - - - - empty column case starts here - - - -
  // autoCreate is enabled: we must create a new level

  // select one from supported level types
  // default level type is preferred
  if (options.levelTypes.empty()) return nullptr;
  int levelType = pref->getDefLevelType();
  if (std::find(options.levelTypes.begin(), options.levelTypes.end(),
                levelType) == options.levelTypes.end())
    levelType = options.levelTypes.front();

  sl                    = scene->createNewLevel(levelType)->getSimpleLevel();
  creation.levelCreated = true;

  // create the drawing
  cell = createFrame(sl, animationSheet ? getNewFrameId(sl, row) : TFrameId(1));
  xsh->setCell(row, col, cell);
  creation.cells.push_back({row, row, CellOps::BlankToNew});
  notify();
  return img.getPointer();
}

//-----------------------------------------------------------------------------

TImage *TDrawingCmd::touchCurrentDrawing(const TouchOptions &options,
                                         TDrawingCreation &creation,
                                         const TXsheetCmdContext &ctx) {
  creation = TDrawingCreation();
  if (ctx.frame->isEditingLevel()) {
    TXshLevel *xl = ctx.level->getLevel();
    return xl ? touchFrame(xl->getSimpleLevel(), ctx.frame->getFid(),
                           options.autoCreate, creation, ctx)
              : nullptr;
  }
  if (ctx.object->isSpline()) return nullptr;
  return touchDrawing(ctx.frame->getFrame(), ctx.column->getColumnIndex(),
                      options, creation, ctx);
}

//=============================================================================
//  Blank and duplicated drawings
//-----------------------------------------------------------------------------

namespace {

class CreateDrawingUndo final : public TUndo, private TDrawingCreationRecord {
  TXsheetCmdContext m_ctx;
  bool m_duplicated;

public:
  CreateDrawingUndo(TXshSimpleLevel *level, const TFrameId &frameId,
                    const TDrawingCreation &creation,
                    const TPaletteP &oldPalette, bool duplicated,
                    const TXsheetCmdContext &ctx)
      : TDrawingCreationRecord(level, frameId, creation, oldPalette, ctx)
      , m_ctx(ctx)
      , m_duplicated(duplicated) {}

  void undo() const override {
    removeLevelAndFrame(m_ctx);
    m_ctx.xsheet->notifyXsheetChanged();
    drawingChanged(m_level.getPointer(), m_frameId, m_ctx);
  }

  void redo() const override {
    insertLevelAndFrame(m_ctx);
    if (!m_duplicated)
      iconsChanged(m_level.getPointer(), {m_frameId}, false, m_ctx);
    m_ctx.xsheet->notifyXsheetChanged();
    drawingChanged(m_level.getPointer(), m_frameId, m_ctx);
  }

  int getSize() const override { return sizeof(*this); }

  std::wstring getHistoryString() override {
    return m_duplicated
               ? uiText("QObject",
                        QT_TRANSLATE_NOOP("QObject", "Duplicate Drawing"))
               : uiText("QObject",
                        QT_TRANSLATE_NOOP("QObject", "Create Blank Drawing"));
  }
  int getHistoryType() override { return HistoryType::Xsheet; }
};

//-----------------------------------------------------------------------------

std::wstring lockedColumnText() {
  return uiText("QObject",
                QT_TRANSLATE_NOOP("QObject", "The current column is locked"));
}

// The current level, or with the animation sheet the one above the cell.
TXshLevel *levelOfCell(int row, int col, const TXsheetCmdContext &ctx) {
  TXshLevel *level = ctx.level->getLevel();
  if (!level && Preferences::instance()->isAutoCreateEnabled() &&
      Preferences::instance()->isAnimationSheetEnabled()) {
    TXsheet *xsh = ctx.xsheet->getXsheet();
    int r0, r1;
    xsh->getCellRange(col, r0, r1);
    for (int r = std::min(r1, row); r > r0; r--) {
      TXshCell cell = xsh->getCell(r, col);
      if (cell.isEmpty()) continue;
      level = cell.m_level.getPointer();
      if (level) break;
    }
  }
  return level;
}

bool hasNoDrawings(TXshLevel *level) {
  const int type = level->getType();
  return type == ZERARYFX_XSHLEVEL || type == PLT_XSHLEVEL ||
         type == SND_XSHLEVEL || type == SND_TXT_XSHLEVEL ||
         type == MESH_XSHLEVEL;
}

bool isReadOnly(TXshLevel *level) {
  return level->getSimpleLevel() && level->getSimpleLevel()->isReadOnly();
}

// Whatever the preferences say: create what is missing, in the hold cells too.
TDrawingCmd::TouchOptions createAnyway(const std::vector<int> &levelTypes) {
  TDrawingCmd::TouchOptions options;
  options.levelTypes    = levelTypes;
  options.autoCreate    = true;
  options.createInHolds = true;
  return options;
}

std::wstring readOnlyText() {
  return uiText("QObject", QT_TRANSLATE_NOOP(
                               "QObject", "The current level is not editable"));
}

}  // namespace

//-----------------------------------------------------------------------------

TCmdResult TDrawingCmd::createBlankDrawing(int row, int col, bool insert,
                                           const std::vector<int> &levelTypes,
                                           const TXsheetCmdContext &ctx) {
  TXsheet *xsh = ctx.xsheet->getXsheet();

  if (col < 0)
    return TCmdResult::failed(
        uiText("QObject", QT_TRANSLATE_NOOP("QObject",
                                            "Unable to create a blank drawing "
                                            "on the camera column")));

  TXshColumn *column = xsh->getColumn(col);
  if (column && column->isLocked())
    return TCmdResult::failed(lockedColumnText());

  ctx.column->setColumnIndex(col);
  // Validate the level preceding an inserted cell, rather than the drawing
  // that will be shifted down. Insertion is only requested after a hold.
  ctx.frame->setCurrentFrame(insert ? row : row + 1);

  if (TXshLevel *level = levelOfCell(row, col, ctx)) {
    if (hasNoDrawings(level))
      return TCmdResult::failed(uiText(
          "QObject",
          QT_TRANSLATE_NOOP("QObject", "Cannot create a blank drawing on the "
                                       "current column")));
    if (isReadOnly(level)) return TCmdResult::failed(readOnlyText());
  }

  // Do not add insertion to history until blank creation succeeds.
  std::unique_ptr<TUndo> insertUndo;
  if (insert) {
    insertUndo.reset(TCellCmd::newInsertCellsUndo(row, col, row, col, ctx));
    xsh->insertCells(row, col, 1);
    ctx.frame->setCurrentFrame(row + 1);
  }

  TDrawingCreation creation;
  TImage *img = touchCurrentDrawing(createAnyway(levelTypes), creation, ctx);

  TXshCell cell       = xsh->getCell(row, col);
  TXshSimpleLevel *sl = cell.getSimpleLevel();

  if (!img || !sl) {
    if (insertUndo) insertUndo->undo();
    return TCmdResult::failed(uiText(
        "QObject", QT_TRANSLATE_NOOP("QObject",
                                     "Unable to create a blank drawing on the "
                                     "current column")));
  }

  if (!creation.frameCreated) {
    if (insertUndo) insertUndo->undo();
    return TCmdResult::failed(uiText(
        "QObject",
        QT_TRANSLATE_NOOP("QObject", "Unable to replace the current drawing "
                                     "with a blank drawing")));
  }

  sl->setDirtyFlag(true);

  const TFrameId fid = cell.getFrameId();
  TUndo *undo =
      new CreateDrawingUndo(sl, fid, creation, sl->getPalette(), false, ctx);
  if (insertUndo) {
    TUndoManager::manager()->beginBlock();
    TUndoManager::manager()->add(insertUndo.release());
    ctx.scene->setDirtyFlag(true);
  }
  TUndoManager::manager()->add(undo);
  if (insert) TUndoManager::manager()->endBlock();

  iconsChanged(sl, {fid}, false, ctx);
  return TCmdResult::ok();
}

//-----------------------------------------------------------------------------

TCmdResult TDrawingCmd::insertBlankDrawing(int row, int col,
                                           const std::vector<int> &levelTypes,
                                           const TXsheetCmdContext &ctx) {
  TXsheet *xsh = ctx.xsheet->getXsheet();

  if (col < 0)
    return TCmdResult::failed(
        uiText("QObject", QT_TRANSLATE_NOOP("QObject",
                                            "Unable to create a blank drawing "
                                            "on the camera column")));

  TXshColumn *column = xsh->getColumn(col);
  if (column && column->isLocked())
    return TCmdResult::failed(lockedColumnText());

  TXshCell cell   = xsh->getCell(row, col);
  int targetRow   = row;
  bool needInsert = false;

  if (!cell.isEmpty()) {
    targetRow = row + 1;
    while (xsh->getCell(targetRow, col) == cell) ++targetRow;
    // Insert only when the next cell is already a drawing.
    needInsert = !xsh->getCell(targetRow, col).isEmpty();
  }

  return createBlankDrawing(targetRow, col, needInsert, levelTypes, ctx);
}

//-----------------------------------------------------------------------------

TCmdResult TDrawingCmd::duplicateDrawing(int row, int col,
                                         const std::vector<int> &levelTypes,
                                         const TXsheetCmdContext &ctx) {
  TXsheet *xsh = ctx.xsheet->getXsheet();

  if (col < 0)
    return TCmdResult::failed(
        uiText("QObject", QT_TRANSLATE_NOOP("QObject",
                                            "There are no drawings in the "
                                            "camera column to duplicate")));

  TXshColumn *column = xsh->getColumn(col);
  if (column && column->isLocked())
    return TCmdResult::failed(lockedColumnText());

  ctx.column->setColumnIndex(col);
  ctx.frame->setCurrentFrame(row + 1);

  if (TXshLevel *level = levelOfCell(row, col, ctx)) {
    if (hasNoDrawings(level))
      return TCmdResult::failed(uiText(
          "QObject",
          QT_TRANSLATE_NOOP("QObject",
                            "Cannot duplicate a drawing in the current "
                            "column")));
    if (isReadOnly(level)) return TCmdResult::failed(readOnlyText());
  }

  TXshCell targetCell = xsh->getCell(row, col);
  TXshCell prevCell   = xsh->getCell(row - 1, col);

  // check if we use the current cell to duplicate or the previous cell
  if (!targetCell.isEmpty() && targetCell != prevCell) {
    // Current cell has a drawing to duplicate and it's not a hold shift focus
    // to next cell as if they selected that one to duplicate into
    prevCell = targetCell;
    ctx.frame->setCurrentFrame(row + 2);
    row++;
  }

  if (prevCell.isEmpty()) return TCmdResult::nothing();
  TXshSimpleLevel *sl = prevCell.getSimpleLevel();
  if (!sl || sl->isSubsequence() || sl->isReadOnly())
    return TCmdResult::nothing();

  TDrawingCreation creation;
  if (!touchCurrentDrawing(createAnyway(levelTypes), creation, ctx))
    return TCmdResult::failed(uiText(
        "QObject", QT_TRANSLATE_NOOP("QObject",
                                     "Unable to duplicate a drawing on the "
                                     "current column")));
  if (!creation.frameCreated)
    return TCmdResult::failed(uiText(
        "QObject",
        QT_TRANSLATE_NOOP("QObject", "Unable to replace the current or next "
                                     "drawing with a duplicate drawing")));

  const TFrameId targetFrame = xsh->getCell(row, col).getFrameId();
  duplicateFrameWithoutUndo(sl, prevCell.getFrameId(), targetFrame, ctx);
  ctx.level->notifyLevelChange();

  creation.levelCreated = false;
  TUndoManager::manager()->add(new CreateDrawingUndo(
      sl, targetFrame, creation, TPaletteP(), true, ctx));
  return TCmdResult::ok();
}

//=============================================================================
//  The frames of a level: parts
//-----------------------------------------------------------------------------

namespace {

// Puts the data's frames in place of the level's; they come from that level.
void pasteFrames(const DrawingDataCore &data, TXshSimpleLevel *sl,
                 std::set<TFrameId> frames, const TXsheetCmdContext &ctx) {
  if (!data.canGetLevelFrames(sl, frames, DrawingDataCore::OVER_SELECTION))
    return;
  {
    TBusyScope busy;
    const DrawingDataCore::Changes changes = data.getLevelFrames(
        sl, frames, DrawingDataCore::OVER_SELECTION, true, true, topXsheet(ctx));
    if (changes.m_xsheet) ctx.xsheet->notifyXsheetChanged();
    if (changes.m_styleAdded)
      reportInfo(TTranslatableText::untranslated(
          "NOTICE: Some styles were added from copied palette."));
  }
  iconsChanged(sl, frames, false, ctx);
  sl->setDirtyFlag(true);
  ctx.level->notifyLevelChange();
  ctx.levelPalette->notifyPaletteChanged();
}

//-----------------------------------------------------------------------------

// A name in the image cache that no other image has or had.
std::string newImageId() {
  static int count = 0;
  return "drawingCmd" + std::to_string(++count);
}

//-----------------------------------------------------------------------------

// A level's frames as they are now: the images, in the image cache for as long
// as this is there, and the hooks.
class StoredFrames final : public DrawingDataCore {
public:
  StoredFrames(TXshSimpleLevel *sl, const std::set<TFrameId> &frames) {
    std::map<TFrameId, std::string> images;
    for (const TFrameId &fid : frames) {
      const std::string id = newImageId();
      TImageCache::instance()->add(id, sl->getFrame(fid, false));
      images[fid] = id;
    }
    setFrames(images, sl, *sl->getHookSet());
  }
  ~StoredFrames() {
    for (const auto &image : m_imageSet)
      TImageCache::instance()->remove(image.second);
  }
};

//-----------------------------------------------------------------------------

// The level's frames get back the numbers they had, the cells too if the
// preference says so.
void renumberBack(TXshSimpleLevel *sl, const std::vector<TFrameId> &oldFids,
                  bool updateXsheet, const TXsheetCmdContext &ctx) {
  if (updateXsheet) {
    std::vector<TFrameId> fids;
    sl->getFids(fids);
    TDrawingCmd::updateXsheet(sl, fids, oldFids, ctx);
  }
  sl->renumber(oldFids);
  sl->setDirtyFlag(true);
}

//-----------------------------------------------------------------------------

// "Add Frames  : Level A : Frame 1, 2"
std::wstring withFrames(const std::wstring &text, TXshSimpleLevel *sl,
                        const std::set<TFrameId> &frames) {
  std::wstring s = withArgs(text, {sl->getName()});
  bool first     = true;
  for (const TFrameId &fid : frames) {
    if (!first) s += L", ";
    first = false;
    s += std::to_wstring(fid.getNumber());
  }
  return s;
}

}  // namespace

//-----------------------------------------------------------------------------

void TDrawingCmd::updateXsheet(TXshSimpleLevel *sl,
                               const std::vector<TFrameId> &oldFids,
                               const std::vector<TFrameId> &newFids,
                               const TXsheetCmdContext &ctx) {
  std::vector<TXshChildLevel *> childLevels;
  if (updateLevelFramesInXsheet(sl, oldFids, newFids, topXsheet(ctx),
                                childLevels))
    ctx.xsheet->notifyXsheetChanged();
}

//-----------------------------------------------------------------------------

void TDrawingCmd::makeSpaceForFrames(TXshSimpleLevel *sl,
                                     const std::set<TFrameId> &framesToInsert,
                                     const TXsheetCmdContext &ctx) {
  if (::makeSpaceForFrames(sl, framesToInsert, topXsheet(ctx)))
    ctx.xsheet->notifyXsheetChanged();
}

//-----------------------------------------------------------------------------

void TDrawingCmd::removeFramesWithoutUndo(TXshSimpleLevel *sl,
                                          const std::set<TFrameId> &frames,
                                          const TXsheetCmdContext &ctx) {
  if (!sl || frames.empty()) return;
  for (const TFrameId &fid : frames) sl->eraseFrame(fid);
  iconsChanged(sl, frames, true, ctx);
  sl->setDirtyFlag(true);
  ctx.level->notifyLevelChange();
}

//-----------------------------------------------------------------------------

void TDrawingCmd::insertFramesWithoutUndo(
    TXshSimpleLevel *sl, const std::map<TFrameId, std::string> &images,
    const TXsheetCmdContext &ctx) {
  if (images.empty() || !sl) return;
  std::set<TFrameId> frames;
  for (const auto &image : images) frames.insert(image.first);

  makeSpaceForFrames(sl, frames, ctx);

  for (const auto &image : images) {
    TImageP img = TImageCache::instance()->get(image.second, false);
    TImageCache::instance()->remove(image.second);
    assert(img);
    sl->setFrame(image.first, img);
  }
  iconsChanged(sl, frames, false, ctx);
  sl->setDirtyFlag(true);
  ctx.level->notifyLevelChange();
}

//-----------------------------------------------------------------------------

void TDrawingCmd::duplicateFrameWithoutUndo(TXshSimpleLevel *sl,
                                            const TFrameId &srcFrame,
                                            const TFrameId &targetFrame,
                                            const TXsheetCmdContext &ctx) {
  if (srcFrame.isNoFrame() || targetFrame.isNoFrame()) return;
  if (srcFrame.isEmptyFrame()) return;

  std::set<TFrameId> frames = {srcFrame};
  DrawingDataCore data;
  data.setLevelFrames(sl, frames);
  pasteFrames(data, sl, {targetFrame}, ctx);
}

//=============================================================================
//  addFrames
//-----------------------------------------------------------------------------

namespace {

void addEmptyFrames(TXshSimpleLevel *sl, const std::set<TFrameId> &frames,
                    const TXsheetCmdContext &ctx) {
  TDrawingCmd::makeSpaceForFrames(sl, frames, ctx);
  for (const TFrameId &fid : frames) {
    sl->setFrame(fid, sl->createEmptyFrame());
    iconsChanged(sl, {fid}, false, ctx);
  }
  sl->setDirtyFlag(true);
}

class AddFramesUndo final : public TUndo {
  TXsheetCmdContext m_ctx;
  TXshSimpleLevelP m_level;
  std::set<TFrameId> m_insertedFids;
  std::vector<TFrameId> m_oldFids;
  bool m_updateXsheet;

public:
  AddFramesUndo(TXshSimpleLevel *level, const std::set<TFrameId> &insertedFids,
                const std::vector<TFrameId> &oldFids,
                const TXsheetCmdContext &ctx)
      : m_ctx(ctx)
      , m_level(level)
      , m_insertedFids(insertedFids)
      , m_oldFids(oldFids)
      , m_updateXsheet(
            Preferences::instance()->isSyncLevelRenumberWithXsheetEnabled()) {}

  void undo() const override {
    TDrawingCmd::removeFramesWithoutUndo(m_level.getPointer(), m_insertedFids,
                                         m_ctx);
    renumberBack(m_level.getPointer(), m_oldFids, m_updateXsheet, m_ctx);
    notify();
  }

  void redo() const override {
    addEmptyFrames(m_level.getPointer(), m_insertedFids, m_ctx);
    notify();
  }

  void notify() const {
    m_ctx.scene->setDirtyFlag(true);
    m_ctx.level->notifyLevelChange();
  }

  int getSize() const override { return sizeof(*this); }

  std::wstring getHistoryString() override {
    return withFrames(
        uiText("QObject", QT_TRANSLATE_NOOP(
                              "QObject", "Add Frames  : Level %1 : Frame ")),
        m_level.getPointer(), m_insertedFids);
  }
  int getHistoryType() override { return HistoryType::FilmStrip; }
};

}  // namespace

//-----------------------------------------------------------------------------

bool TDrawingCmd::addFrames(TXshSimpleLevel *sl, int start, int end, int step,
                            const TXsheetCmdContext &ctx) {
  if (start < 1 || step < 1 || start > end || !sl || sl->isSubsequence() ||
      sl->isReadOnly())
    return false;

  std::vector<TFrameId> oldFids;
  sl->getFids(oldFids);

  TFrameId tmplFid;
  if (!oldFids.empty()) tmplFid = oldFids.front();

  std::set<TFrameId> fidsToInsert;
  for (int frame = start; frame <= end; frame += step)
    fidsToInsert.insert(TFrameId(frame, std::wstring(),
                                 tmplFid.getZeroPadding(),
                                 tmplFid.getStartSeqInd()));

  addEmptyFrames(sl, fidsToInsert, ctx);

  AddFramesUndo *undo = new AddFramesUndo(sl, fidsToInsert, oldFids, ctx);
  TUndoManager::manager()->add(undo);
  undo->notify();
  return true;
}

//=============================================================================
//  removeFrames
//-----------------------------------------------------------------------------

namespace {

class RemoveFramesUndo final : public TUndo {
  TXsheetCmdContext m_ctx;
  TXshSimpleLevelP m_level;
  std::set<TFrameId> m_frames;
  std::unique_ptr<StoredFrames> m_oldData;

public:
  RemoveFramesUndo(TXshSimpleLevel *level, const std::set<TFrameId> &frames,
                   std::unique_ptr<StoredFrames> oldData,
                   const TXsheetCmdContext &ctx)
      : m_ctx(ctx)
      , m_level(level)
      , m_frames(frames)
      , m_oldData(std::move(oldData)) {}

  void undo() const override {
    pasteFrames(*m_oldData, m_level.getPointer(), m_frames, m_ctx);
    m_ctx.xsheet->notifyXsheetChanged();
  }

  void redo() const override {
    TDrawingCmd::removeFramesWithoutUndo(m_level.getPointer(), m_frames, m_ctx);
  }

  int getSize() const override { return sizeof(*this); }

  std::wstring getHistoryString() override {
    return withFrames(
        uiText("QObject", QT_TRANSLATE_NOOP(
                              "QObject", "Remove Frames  : Level %1 : Frame ")),
        m_level.getPointer(), m_frames);
  }
  int getHistoryType() override { return HistoryType::FilmStrip; }
};

}  // namespace

//-----------------------------------------------------------------------------

bool TDrawingCmd::removeFrames(TXshSimpleLevel *sl,
                               const std::set<TFrameId> &frames,
                               const TXsheetCmdContext &ctx) {
  if (!sl || frames.empty() || sl->isSubsequence() || sl->isReadOnly())
    return false;

  std::unique_ptr<StoredFrames> oldData(new StoredFrames(sl, frames));
  removeFramesWithoutUndo(sl, frames, ctx);
  TUndoManager::manager()->add(
      new RemoveFramesUndo(sl, frames, std::move(oldData), ctx));
  return true;
}

//=============================================================================
//  clearFrames
//-----------------------------------------------------------------------------

namespace {

// NOTE: redoing cannot clear again, which makes a NEW empty frame: the
// changes made to the first one afterwards, which come next in the history,
// would be lost.
class ClearFramesUndo final : public TUndo {
  TXsheetCmdContext m_ctx;
  TXshSimpleLevelP m_level;
  std::set<TFrameId> m_frames;
  std::unique_ptr<StoredFrames> m_oldData;
  std::unique_ptr<DrawingDataCore> m_newData;

public:
  ClearFramesUndo(TXshSimpleLevel *level, const std::set<TFrameId> &frames,
                  std::unique_ptr<StoredFrames> oldData,
                  std::unique_ptr<DrawingDataCore> newData,
                  const TXsheetCmdContext &ctx)
      : m_ctx(ctx)
      , m_level(level)
      , m_frames(frames)
      , m_oldData(std::move(oldData))
      , m_newData(std::move(newData)) {}

  void undo() const override {
    pasteFrames(*m_oldData, m_level.getPointer(), m_frames, m_ctx);
  }
  void redo() const override {
    pasteFrames(*m_newData, m_level.getPointer(), m_frames, m_ctx);
  }

  int getSize() const override { return sizeof(*this); }

  std::wstring getHistoryString() override {
    return withFrames(
        uiText("QObject", QT_TRANSLATE_NOOP(
                              "QObject", "Delete Frames  : Level %1 : Frame ")),
        m_level.getPointer(), m_frames);
  }
  int getHistoryType() override { return HistoryType::FilmStrip; }
};

}  // namespace

//-----------------------------------------------------------------------------

bool TDrawingCmd::clearFrames(TXshSimpleLevel *sl,
                              const std::set<TFrameId> &frames,
                              const TXsheetCmdContext &ctx) {
  if (!sl || frames.empty()) return false;

  if (sl->isReadOnly()) {
    const std::set<TFrameId> editableFrames = sl->getEditableRange();
    if (editableFrames.empty()) return false;
    for (const TFrameId &fid : frames)
      if (editableFrames.count(fid) == 0) return false;
  }

  std::unique_ptr<StoredFrames> oldData(new StoredFrames(sl, frames));
  for (const TFrameId &fid : frames) {
    TImageP emptyFrame = sl->createEmptyFrame();
    sl->eraseFrame(fid);
    sl->setFrame(fid, emptyFrame);
  }
  iconsChanged(sl, frames, false, ctx);
  ctx.level->notifyLevelChange();
  sl->setDirtyFlag(true);

  std::set<TFrameId> cleared = frames;
  std::unique_ptr<DrawingDataCore> newData(new DrawingDataCore());
  newData->setLevelFrames(sl, cleared);
  TUndoManager::manager()->add(new ClearFramesUndo(
      sl, frames, std::move(oldData), std::move(newData), ctx));
  return true;
}

//=============================================================================
//  duplicateFrames
//-----------------------------------------------------------------------------

namespace {

std::set<TFrameId> insertDuplicates(TXshSimpleLevel *sl,
                                    const std::set<TFrameId> &frames,
                                    const TXsheetCmdContext &ctx) {
  const TFrameId insertPoint = (*frames.rbegin()) + 1;

  std::map<TFrameId, std::string> images;
  std::set<TFrameId> newFrames;
  int i = 0;
  for (const TFrameId &fid : frames) {
    TImageP img          = sl->getFrame(fid, false);
    const std::string id = "dupFrames" + std::to_string((uintptr_t)sl) + "-" +
                           std::to_string(fid.getNumber());
    TImageCache::instance()->add(id, img ? TImageP(img->cloneImage()) : img);
    images[insertPoint + i] = id;
    newFrames.insert(insertPoint + i);
    ++i;
  }
  TDrawingCmd::insertFramesWithoutUndo(sl, images, ctx);
  return newFrames;
}

class DuplicateFramesUndo final : public TUndo {
  TXsheetCmdContext m_ctx;
  TXshSimpleLevelP m_level;
  std::vector<TFrameId> m_oldFids;
  std::set<TFrameId> m_newFrames;
  std::set<TFrameId> m_frames;
  bool m_updateXsheet;

public:
  DuplicateFramesUndo(TXshSimpleLevel *level,
                      const std::vector<TFrameId> &oldFids,
                      const std::set<TFrameId> &newFrames,
                      const std::set<TFrameId> &frames,
                      const TXsheetCmdContext &ctx)
      : m_ctx(ctx)
      , m_level(level)
      , m_oldFids(oldFids)
      , m_newFrames(newFrames)
      , m_frames(frames)
      , m_updateXsheet(
            Preferences::instance()->isSyncLevelRenumberWithXsheetEnabled()) {}

  void undo() const override {
    TDrawingCmd::removeFramesWithoutUndo(m_level.getPointer(), m_newFrames,
                                         m_ctx);
    renumberBack(m_level.getPointer(), m_oldFids, m_updateXsheet, m_ctx);
    m_ctx.level->notifyLevelChange();
  }
  void redo() const override {
    insertDuplicates(m_level.getPointer(), m_frames, m_ctx);
    m_ctx.scene->setDirtyFlag(true);
  }
  int getSize() const override { return sizeof(*this); }

  std::wstring getHistoryString() override {
    return withArgs(uiText("QObject", QT_TRANSLATE_NOOP(
                                          "QObject", "Duplicate  : Level %1")),
                    {m_level->getName()});
  }
  int getHistoryType() override { return HistoryType::FilmStrip; }
};

}  // namespace

//-----------------------------------------------------------------------------

bool TDrawingCmd::duplicateFrames(TXshSimpleLevel *sl,
                                  const std::set<TFrameId> &frames,
                                  const TXsheetCmdContext &ctx) {
  if (frames.empty() || !sl || sl->isSubsequence() || sl->isReadOnly())
    return false;

  std::vector<TFrameId> oldFids;
  sl->getFids(oldFids);
  const std::set<TFrameId> newFrames = insertDuplicates(sl, frames, ctx);
  TUndoManager::manager()->add(
      new DuplicateFramesUndo(sl, oldFids, newFrames, frames, ctx));
  ctx.scene->setDirtyFlag(true);
  return true;
}
